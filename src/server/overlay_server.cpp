#include "overlay_server.hpp"

#include "model/overlay_state.hpp"
#include "persist/file_io.hpp"

#include <ixwebsocket/IXHttpServer.h>
#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocket.h>

#include <algorithm>
#include <cctype>
#include <chrono>

namespace fs = std::filesystem;

namespace rp {

namespace {

constexpr int kMaxPinFailures = 5;
constexpr auto kPinLockout = std::chrono::seconds(60);

bool isLoopback(const std::string &ip)
{
	return ip == "127.0.0.1" || ip == "::1" || ip.rfind("127.", 0) == 0 || ip == "::ffff:127.0.0.1";
}

std::string percentDecode(const std::string &s, bool *ok)
{
	std::string out;
	*ok = true;
	for (std::size_t i = 0; i < s.size(); ++i) {
		if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
		    std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
			out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
			i += 2;
		} else if (s[i] == '+') {
			out += ' ';
		} else {
			out += s[i];
		}
	}
	if (out.find('\0') != std::string::npos)
		*ok = false;
	return out;
}

// Constant-time compare so the PIN can't be guessed by timing.
bool sameSecret(const std::string &a, const std::string &b)
{
	if (a.size() != b.size())
		return false;
	unsigned char diff = 0;
	for (std::size_t i = 0; i < a.size(); ++i)
		diff |= static_cast<unsigned char>(a[i] ^ b[i]);
	return diff == 0;
}

ix::HttpResponsePtr response(int code, const std::string &desc, const std::string &type, std::string body)
{
	ix::WebSocketHttpHeaders h;
	h["Content-Type"] = type;
	h["Cache-Control"] = "no-cache";
	h["X-Content-Type-Options"] = "nosniff";
	return std::make_shared<ix::HttpResponse>(code, desc, ix::HttpErrorCode::Ok, h, std::move(body));
}

ix::HttpResponsePtr notFound()
{
	return response(404, "Not Found", "text/plain; charset=utf-8", "Not found\n");
}

ix::HttpResponsePtr redirect(const std::string &location)
{
	auto r = response(302, "Found", "text/plain; charset=utf-8", "");
	r->headers["Location"] = location;
	return r;
}

// Serves `root/<rel>` if it resolves to a regular file inside `root`.
ix::HttpResponsePtr serveFile(const fs::path &root, const std::string &rel)
{
	if (rel.empty() || rel.find("..") != std::string::npos || rel.find('\\') != std::string::npos ||
	    rel.find(':') != std::string::npos)
		return notFound();
	std::error_code ec;
	const fs::path base = fs::weakly_canonical(root, ec);
	if (ec)
		return notFound();
	const fs::path file = fs::weakly_canonical(base / fs::u8path(rel), ec);
	if (ec)
		return notFound();
	const auto b = base.u8string(), f = file.u8string();
	if (f.size() <= b.size() || f.compare(0, b.size(), b) != 0 || !fs::is_regular_file(file, ec))
		return notFound();
	auto data = readFile(file);
	if (!data)
		return notFound();
	return response(200, "OK", OverlayServer::contentType(file), std::move(*data));
}

} // namespace

OverlayServer::OverlayServer() = default;

OverlayServer::~OverlayServer()
{
	stop();
}

std::string OverlayServer::contentType(const fs::path &file)
{
	std::string ext = file.extension().u8string();
	std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
	if (ext == ".css") return "text/css; charset=utf-8";
	if (ext == ".js") return "text/javascript; charset=utf-8";
	if (ext == ".json") return "application/json; charset=utf-8";
	if (ext == ".svg") return "image/svg+xml";
	if (ext == ".png") return "image/png";
	if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
	if (ext == ".webp") return "image/webp";
	if (ext == ".gif") return "image/gif";
	if (ext == ".ttf") return "font/ttf";
	if (ext == ".woff2") return "font/woff2";
	if (ext == ".woff") return "font/woff";
	return "application/octet-stream";
}

bool OverlayServer::validThemeId(const std::string &id)
{
	return !id.empty() && id.size() <= 40 && std::all_of(id.begin(), id.end(), [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
	});
}

std::map<std::string, std::string> OverlayServer::parseQuery(const std::string &uri, std::string *path)
{
	std::map<std::string, std::string> q;
	const auto qpos = uri.find('?');
	bool ok = true;
	if (path)
		*path = percentDecode(uri.substr(0, qpos), &ok);
	if (!ok && path)
		path->clear();
	if (qpos == std::string::npos)
		return q;
	std::string rest = uri.substr(qpos + 1);
	const auto hash = rest.find('#');
	if (hash != std::string::npos)
		rest.resize(hash);
	std::size_t start = 0;
	while (start <= rest.size()) {
		const auto amp = rest.find('&', start);
		const std::string pair = rest.substr(start, amp == std::string::npos ? std::string::npos : amp - start);
		const auto eq = pair.find('=');
		bool k = true, v = true;
		if (!pair.empty())
			q[percentDecode(pair.substr(0, eq), &k)] =
				eq == std::string::npos ? std::string() : percentDecode(pair.substr(eq + 1), &v);
		if (amp == std::string::npos)
			break;
		start = amp + 1;
	}
	return q;
}

std::string OverlayServer::host() const
{
	return cfg_.phoneEnabled ? "0.0.0.0" : "127.0.0.1";
}

std::string OverlayServer::overlayUrl(const std::string &view) const
{
	return "http://127.0.0.1:" + std::to_string(port_.load()) + "/overlay?view=" + (view == "endline" ? "endline" : "side");
}

void OverlayServer::setActionHandler(ActionHandler h)
{
	std::lock_guard<std::mutex> lk(mu_);
	onAction_ = std::move(h);
}

void OverlayServer::setClientsHandler(ClientsHandler h)
{
	std::lock_guard<std::mutex> lk(mu_);
	onClients_ = std::move(h);
}

void OverlayServer::setEventDir(const fs::path &dir)
{
	std::lock_guard<std::mutex> lk(mu_);
	eventDir_ = dir;
}

std::string OverlayServer::currentTheme() const
{
	std::lock_guard<std::mutex> lk(mu_);
	return theme_;
}

bool OverlayServer::start(const ServerConfig &config, std::string *error)
{
	stop();
	ix::initNetSystem();
	cfg_ = config;
	if (cfg_.pin.size() < 4)
		cfg_.phoneEnabled = false; // never open the LAN without a PIN
	{
		std::lock_guard<std::mutex> lk(mu_);
		eventDir_ = cfg_.eventDir;
	}

	std::string lastError;
	for (int p = cfg_.port; p <= cfg_.port + cfg_.portRange; ++p) {
		auto server = std::make_unique<ix::HttpServer>(p, host());
		server->setOnConnectionCallback(
			[this](ix::HttpRequestPtr req, std::shared_ptr<ix::ConnectionState> cs) -> ix::HttpResponsePtr {
				if (req->method != "GET" && req->method != "HEAD")
					return response(405, "Method Not Allowed", "text/plain; charset=utf-8", "");
				std::string path;
				const auto query = parseQuery(req->uri, &path);
				const bool remote = !isLoopback(cs->getRemoteIp());

				if (path.rfind("/fonts/", 0) == 0)
					return serveFile(cfg_.themesDir.parent_path() / "fonts", path.substr(7));
				if (path == "/phone" || path == "/phone/")
					return cfg_.phoneEnabled ? serveFile(cfg_.phoneDir, "index.html") : notFound();
				if (path.rfind("/phone/", 0) == 0)
					return cfg_.phoneEnabled ? serveFile(cfg_.phoneDir, path.substr(7)) : notFound();
				if (remote)
					return notFound(); // the LAN only ever gets the phone page

				if (path == "/" || path == "/overlay") {
					auto it = query.find("theme");
					std::string theme = it != query.end() && validThemeId(it->second) ? it->second : currentTheme();
					std::string loc = "/themes/" + theme + "/index.html";
					const auto q = req->uri.find('?');
					if (q != std::string::npos)
						loc += req->uri.substr(q);
					return redirect(loc);
				}
				if (path.rfind("/themes/", 0) == 0) {
					const std::string rest = path.substr(8);
					const auto slash = rest.find('/');
					if (slash == std::string::npos)
						return notFound();
					const std::string id = rest.substr(0, slash);
					if (!validThemeId(id))
						return notFound();
					return serveFile(cfg_.themesDir / id, rest.substr(slash + 1));
				}
				if (path.rfind("/assets/", 0) == 0) {
					fs::path dir;
					{
						std::lock_guard<std::mutex> lk(mu_);
						dir = eventDir_;
					}
					const auto file = resolveAssetPath(dir, path.substr(8));
					if (!file)
						return notFound();
					auto data = readFile(*file);
					if (!data)
						return notFound();
					return response(200, "OK", contentType(*file), std::move(*data));
				}
				if (path == "/state") {
					std::lock_guard<std::mutex> lk(mu_);
					return response(200, "OK", "application/json; charset=utf-8",
							lastStateMsg_.empty() ? std::string("{}") : lastStateMsg_);
				}
				return notFound();
			});

		server->setOnClientMessageCallback(
			[this](std::shared_ptr<ix::ConnectionState> cs, ix::WebSocket &ws, const ix::WebSocketMessagePtr &msg) {
				std::map<std::string, std::string> headers;
				if (msg->type == ix::WebSocketMessageType::Open)
					for (const auto &h : msg->openInfo.headers)
						headers[h.first] = h.second;
				handleWsMessage(cs->getId(), cs->getRemoteIp(), static_cast<int>(msg->type), msg->str, headers, &ws);
			});

		const auto res = server->listen();
		if (res.first) {
			server->start();
			http_ = std::move(server);
			port_ = p;
			running_ = true;
			{
				std::lock_guard<std::mutex> lk(qmu_);
				stopBroadcast_ = false;
				queue_.clear();
			}
			broadcaster_ = std::thread([this] { broadcastLoop(); });
			return true;
		}
		lastError = res.second;
	}
	if (error)
		*error = "no free port in " + std::to_string(cfg_.port) + "-" + std::to_string(cfg_.port + cfg_.portRange) +
			 ": " + lastError;
	return false;
}

void OverlayServer::stop()
{
	// Join the broadcaster before the server goes away: it iterates the server's clients.
	{
		std::lock_guard<std::mutex> lk(qmu_);
		stopBroadcast_ = true;
	}
	qcv_.notify_all();
	if (broadcaster_.joinable())
		broadcaster_.join();
	if (http_) {
		http_->stop();
		http_.reset();
	}
	running_ = false;
	{
		std::lock_guard<std::mutex> lk(mu_);
		clients_.clear();
	}
	overlays_ = 0;
}

void OverlayServer::handleWsMessage(const std::string &connId, const std::string &remoteIp, int type,
				    const std::string &text, const std::map<std::string, std::string> &openHeaders,
				    void *socket)
{
	auto &ws = *static_cast<ix::WebSocket *>(socket);
	const auto msgType = static_cast<ix::WebSocketMessageType>(type);
	auto sendError = [&ws](const char *reason) {
		Json e = Json::object();
		e.set("type", "error");
		e.set("reason", reason);
		ws.sendText(e.dump());
	};
	auto countOverlays = [this]() {
		int n = 0;
		for (const auto &c : clients_)
			n += c.second.role == "overlay" ? 1 : 0;
		return n;
	};

	if (msgType == ix::WebSocketMessageType::Open) {
		// Block cross-site WebSocket hijacking: a browser page may only connect from our own
		// origin. Browsers always send an http(s)/null Origin; native clients (IXWebSocket,
		// Companion scripts) send none or "ws://<host>", which a web page cannot forge.
		auto origin = openHeaders.end(), hostH = openHeaders.end();
		for (auto it = openHeaders.begin(); it != openHeaders.end(); ++it) {
			std::string k = it->first;
			std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (k == "origin")
				origin = it;
			else if (k == "host")
				hostH = it;
		}
		const bool sameOrigin = hostH != openHeaders.end() && origin != openHeaders.end() &&
					(origin->second == "http://" + hostH->second ||
					 origin->second == "ws://" + hostH->second);
		if (origin != openHeaders.end() && !sameOrigin) {
			ws.close(4003, "origin not allowed");
			return;
		}
		Client c;
		c.remote = !isLoopback(remoteIp);
		std::string last;
		{
			std::lock_guard<std::mutex> lk(mu_);
			clients_[connId] = c;
			last = lastStateMsg_;
		}
		if (!last.empty())
			ws.sendText(last);
		return;
	}

	if (msgType == ix::WebSocketMessageType::Close || msgType == ix::WebSocketMessageType::Error) {
		ClientsHandler cb;
		int n = 0;
		{
			std::lock_guard<std::mutex> lk(mu_);
			clients_.erase(connId);
			n = countOverlays();
			cb = onClients_;
		}
		overlays_ = n;
		if (cb)
			cb(n);
		return;
	}

	if (msgType != ix::WebSocketMessageType::Message || text.size() > 64 * 1024)
		return;
	const auto j = Json::parse(text);
	if (!j || !j->isObject())
		return sendError("bad json");
	const std::string mtype = (*j)["type"].asString();

	if (mtype == "hello") {
		static std::mutex failMu;
		static std::map<std::string, std::pair<int, std::chrono::steady_clock::time_point>> failures;
		const std::string role = (*j)["role"].asString();
		bool authorised = false;
		if (role == "phone") {
			std::lock_guard<std::mutex> fl(failMu);
			auto &f = failures[remoteIp];
			if (f.first >= kMaxPinFailures && std::chrono::steady_clock::now() < f.second)
				return sendError("too many attempts");
			authorised = cfg_.phoneEnabled && sameSecret((*j)["pin"].asString(), cfg_.pin);
			if (!authorised) {
				f.first += 1;
				f.second = std::chrono::steady_clock::now() + kPinLockout;
			} else {
				f = {0, {}};
			}
		}
		ClientsHandler cb;
		int n = 0;
		bool remote = false;
		{
			std::lock_guard<std::mutex> lk(mu_);
			auto &c = clients_[connId];
			c.role = role == "overlay" || role == "phone" || role == "control" ? role : "";
			c.authorised = authorised;
			remote = c.remote;
			n = countOverlays();
			cb = onClients_;
		}
		overlays_ = n;
		if (cb)
			cb(n);
		if (role == "phone" && !authorised)
			return sendError("bad pin");
		if (role == "control" && remote)
			return sendError("control is local only");
		Json ok = Json::object();
		ok.set("type", "welcome");
		ok.set("role", role);
		ws.sendText(ok.dump());
		return;
	}

	// Phone heartbeat: answer with the newest state revision so the phone can tell it missed one.
	if (mtype == "ping") {
		Json pong = Json::object();
		pong.set("type", "pong");
		{
			std::lock_guard<std::mutex> lk(mu_);
			pong.set("rev", static_cast<double>(rev_));
		}
		ws.sendText(pong.dump());
		return;
	}
	// Resend the current state (after a reconnect, a missed update, or the phone waking up).
	if (mtype == "sync") {
		std::string last;
		{
			std::lock_guard<std::mutex> lk(mu_);
			last = lastStateMsg_;
		}
		if (!last.empty())
			ws.sendText(last);
		return;
	}

	if (mtype == "action") {
		ActionHandler handler;
		bool allowed = false;
		{
			std::lock_guard<std::mutex> lk(mu_);
			const auto it = clients_.find(connId);
			if (it != clients_.end()) {
				const Client &c = it->second;
				if (c.role == "phone")
					allowed = c.authorised;
				else if (c.role != "overlay")
					allowed = !c.remote; // local tools; overlays may not send actions
			}
			handler = onAction_;
		}
		if (!allowed)
			return sendError("not allowed");
		if (handler)
			handler(*j);
		return;
	}
	sendError("unknown type");
}

void OverlayServer::enqueue(std::string msg)
{
	{
		std::lock_guard<std::mutex> lk(qmu_);
		queue_.push_back(std::move(msg));
	}
	qcv_.notify_one();
}

void OverlayServer::publishState(const Json &state)
{
	std::string msg;
	{
		std::lock_guard<std::mutex> lk(mu_);
		const std::string &t = state["settings"]["theme"].asString();
		if (validThemeId(t))
			theme_ = t;
		msg = stateMessage(state, ++rev_).dump();
		lastStateMsg_ = msg;
	}
	{
		// Only the newest state matters: drop older states that haven't been sent yet.
		std::lock_guard<std::mutex> lk(qmu_);
		queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
					    [](const std::string &m) { return m.rfind("{\"type\":\"state\"", 0) == 0; }),
			     queue_.end());
		queue_.push_back(std::move(msg));
	}
	qcv_.notify_one();
}

void OverlayServer::publishEvent(const Json &eventMessage)
{
	enqueue(eventMessage.dump());
}

void OverlayServer::broadcastLoop()
{
	for (;;) {
		std::vector<std::string> batch;
		{
			std::unique_lock<std::mutex> lk(qmu_);
			qcv_.wait(lk, [&] { return stopBroadcast_ || !queue_.empty(); });
			if (stopBroadcast_)
				return;
			batch.swap(queue_);
		}
		if (!http_)
			continue;
		for (const auto &client : http_->getClients())
			for (const auto &m : batch)
				client->sendText(m);
	}
}

} // namespace rp
