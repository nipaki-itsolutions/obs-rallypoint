// OverlayServer end-to-end on localhost: HTTP routes, WebSocket state push, permissions.
#include "model/overlay_state.hpp"
#include "model/serialize.hpp"
#include "server/overlay_server.hpp"
#include "test_helpers.hpp"

#include <ixwebsocket/IXHttpClient.h>
#include <ixwebsocket/IXWebSocket.h>

#include <condition_variable>
#include <fstream>
#include <mutex>

using namespace rp;
namespace fs = std::filesystem;

namespace {

struct Inbox {
	std::mutex mu;
	std::condition_variable cv;
	std::vector<std::string> messages;
	bool open = false;
	bool closed = false;
	int closeCode = 0;

	bool waitFor(const std::function<bool()> &pred, int ms = 3000)
	{
		std::unique_lock<std::mutex> lk(mu);
		return cv.wait_for(lk, std::chrono::milliseconds(ms), pred);
	}
	bool waitMessage(const std::string &needle, int ms = 3000)
	{
		return waitFor([&] {
			for (const auto &m : messages)
				if (m.find(needle) != std::string::npos)
					return true;
			return false;
		}, ms);
	}
};

std::unique_ptr<ix::WebSocket> connectWs(int port, Inbox &in, const std::string &origin = {})
{
	auto ws = std::make_unique<ix::WebSocket>();
	ws->setUrl("ws://127.0.0.1:" + std::to_string(port) + "/ws");
	ws->disableAutomaticReconnection();
	if (!origin.empty())
		ws->setExtraHeaders({{"Origin", origin}});
	ws->setOnMessageCallback([&in](const ix::WebSocketMessagePtr &msg) {
		std::lock_guard<std::mutex> lk(in.mu);
		if (msg->type == ix::WebSocketMessageType::Open)
			in.open = true;
		else if (msg->type == ix::WebSocketMessageType::Message)
			in.messages.push_back(msg->str);
		else if (msg->type == ix::WebSocketMessageType::Close) {
			in.closed = true;
			in.closeCode = msg->closeInfo.code;
		}
		in.cv.notify_all();
	});
	ws->start();
	return ws;
}

ix::HttpResponsePtr httpGet(int port, const std::string &path)
{
	ix::HttpClient client;
	auto args = client.createRequest();
	args->followRedirects = false;
	args->connectTimeout = 3;
	args->transferTimeout = 3;
	return client.get("http://127.0.0.1:" + std::to_string(port) + path, args);
}

struct Fixture {
	rp::test::TempDir dir;
	OverlayServer server;
	std::mutex amu;
	std::vector<std::string> actions;

	explicit Fixture(bool phone = false)
	{
		fs::create_directories(dir.path() / "event" / "assets");
		std::ofstream(dir.path() / "event" / "assets" / "logo.png", std::ios::binary) << "PNG";
		std::ofstream(dir.path() / "event" / "event.json", std::ios::binary) << "{}";
		ServerConfig cfg;
		cfg.port = 47390;
		cfg.themesDir = fs::u8path(std::string(RP_SOURCE_DIR) + "/data/themes");
		cfg.phoneDir = fs::u8path(std::string(RP_SOURCE_DIR) + "/data/phone");
		cfg.eventDir = dir.path() / "event";
		cfg.phoneEnabled = phone;
		cfg.pin = "4321";
		server.setActionHandler([this](const Json &msg) {
			std::lock_guard<std::mutex> lk(amu);
			actions.push_back(msg["action"].asString());
		});
		std::string err;
		REQUIRE_MESSAGE(server.start(cfg, &err), err);

		auto ev = eventFromJson(rp::test::loadJsonFile("examples/sample-event.json"));
		REQUIRE(ev);
		MatchEngine engine(ev->findMatch("m1")->setup());
		server.publishState(overlayState(*ev, engine, Visibility{}));
	}
	std::size_t actionCount()
	{
		std::lock_guard<std::mutex> lk(amu);
		return actions.size();
	}
};

} // namespace

TEST_CASE("server: HTTP routes")
{
	Fixture f;
	const int port = f.server.port();
	CHECK(port >= 47390);

	auto r = httpGet(port, "/overlay?view=side");
	CHECK(r->statusCode == 302);
	CHECK(r->headers["Location"] == "/themes/broadcast-dark/index.html?view=side");
	CHECK(httpGet(port, "/overlay?theme=classic-led")->headers["Location"] == "/themes/classic-led/index.html?theme=classic-led");
	CHECK(httpGet(port, "/overlay?theme=../../x")->headers["Location"].rfind("/themes/broadcast-dark/", 0) == 0);

	r = httpGet(port, "/themes/broadcast-dark/index.html");
	CHECK(r->statusCode == 200);
	CHECK(r->headers["Content-Type"].rfind("text/html", 0) == 0);
	CHECK(httpGet(port, "/themes/broadcast-dark/style.css")->headers["Content-Type"].rfind("text/css", 0) == 0);

	r = httpGet(port, "/assets/logo.png");
	CHECK(r->statusCode == 200);
	CHECK(r->body == "PNG");
	CHECK(r->headers["Content-Type"] == "image/png");

	// Path traversal in every flavour is refused.
	CHECK(httpGet(port, "/assets/../event.json")->statusCode == 404);
	CHECK(httpGet(port, "/assets/%2e%2e/event.json")->statusCode == 404);
	CHECK(httpGet(port, "/themes/broadcast-dark/../../../CMakeLists.txt")->statusCode == 404);
	CHECK(httpGet(port, "/themes/broadcast-dark/%2e%2e/%2e%2e/%2e%2e/CMakeLists.txt")->statusCode == 404);
	CHECK(httpGet(port, "/themes/..%5c..%5cCMakeLists.txt/x")->statusCode == 404);
	CHECK(httpGet(port, "/nope")->statusCode == 404);

	r = httpGet(port, "/state");
	CHECK(r->statusCode == 200);
	auto j = Json::parse(r->body);
	REQUIRE(j);
	CHECK((*j)["type"].asString() == "state");
	CHECK((*j)["state"]["match"]["points"]["A"].asInt() == 24);

	CHECK(httpGet(port, "/phone")->statusCode == 404); // off by default
}

TEST_CASE("server: overlays get state on connect and on every publish; they may not send actions")
{
	Fixture f;
	Inbox in;
	auto ws = connectWs(f.server.port(), in);
	REQUIRE(in.waitFor([&] { return in.open; }));
	REQUIRE(in.waitMessage("\"type\":\"state\""));
	ws->sendText(R"({"type":"hello","role":"overlay"})");
	REQUIRE(in.waitMessage("welcome"));
	CHECK(f.server.overlayClients() == 1);

	ws->sendText(R"({"type":"action","action":"point","team":"A"})");
	REQUIRE(in.waitMessage("not allowed"));
	CHECK(f.actionCount() == 0);

	// A new state reaches the client with a higher rev.
	auto ev = eventFromJson(rp::test::loadJsonFile("examples/sample-event.json"));
	MatchEngine engine(ev->findMatch("m1")->setup());
	engine.apply(Action::point(TeamId::B));
	f.server.publishState(overlayState(*ev, engine, Visibility{}));
	REQUIRE(in.waitMessage("\"rev\":2"));
	ws->stop();
}

TEST_CASE("server: local control clients can send actions; foreign origins are refused")
{
	Fixture f;
	Inbox in;
	auto ws = connectWs(f.server.port(), in);
	REQUIRE(in.waitFor([&] { return in.open; }));
	ws->sendText(R"({"type":"hello","role":"control"})");
	REQUIRE(in.waitMessage("welcome"));
	ws->sendText(R"({"type":"action","action":"point","team":"A"})");
	REQUIRE(in.waitFor([&] { return f.actionCount() == 1; }) );
	ws->stop();

	Inbox evil;
	auto bad = connectWs(f.server.port(), evil, "http://evil.example");
	REQUIRE(evil.waitFor([&] { return evil.closed; }));
	CHECK(evil.closeCode == 4003);
	bad->stop();

	Inbox same;
	auto good = connectWs(f.server.port(), same, "http://127.0.0.1:" + std::to_string(f.server.port()));
	CHECK(same.waitFor([&] { return same.open; }));
	good->stop();
}

TEST_CASE("server: phone needs the PIN, and guessing is locked out")
{
	Fixture f(true);
	auto page = httpGet(f.server.port(), "/phone");
	CHECK(page->statusCode == 200);
	CHECK(page->body.find("Phone scoring") != std::string::npos);

	Inbox in;
	auto ws = connectWs(f.server.port(), in);
	REQUIRE(in.waitFor([&] { return in.open; }));
	ws->sendText(R"({"type":"hello","role":"phone","pin":"0000"})");
	REQUIRE(in.waitMessage("bad pin"));
	ws->sendText(R"({"type":"action","action":"point","team":"A"})");
	REQUIRE(in.waitMessage("not allowed"));
	CHECK(f.actionCount() == 0);
	ws->sendText(R"({"type":"hello","role":"phone","pin":"4321"})");
	REQUIRE(in.waitMessage("welcome"));
	ws->sendText(R"({"type":"action","action":"point","team":"A"})");
	REQUIRE(in.waitFor([&] { return f.actionCount() == 1; }));
	ws->stop();
}

TEST_CASE("server: query parsing and helpers")
{
	std::string path;
	auto q = OverlayServer::parseQuery("/overlay?theme=arena-gold&view=endline&x=a%20b", &path);
	CHECK(path == "/overlay");
	CHECK(q["theme"] == "arena-gold");
	CHECK(q["view"] == "endline");
	CHECK(q["x"] == "a b");
	CHECK(OverlayServer::validThemeId("broadcast-dark"));
	CHECK_FALSE(OverlayServer::validThemeId("../x"));
	CHECK_FALSE(OverlayServer::validThemeId(""));
	CHECK(OverlayServer::contentType("a.SVG") == "image/svg+xml");
}

TEST_CASE("server: heartbeat ping answers with the newest rev; sync resends the current state")
{
	Fixture f(true);
	Inbox in;
	auto ws = connectWs(f.server.port(), in);
	REQUIRE(in.waitFor([&] { return in.open; }));
	REQUIRE(in.waitMessage("\"type\":\"state\""));
	ws->sendText(R"({"type":"ping"})");
	REQUIRE(in.waitMessage("\"type\":\"pong\""));
	{
		std::lock_guard<std::mutex> lk(in.mu);
		bool found = false;
		for (const auto &m : in.messages)
			if (m.find("pong") != std::string::npos) {
				const auto j = Json::parse(m);
				REQUIRE(j);
				CHECK((*j)["rev"].asInt() == 1);
				found = true;
			}
		CHECK(found);
		in.messages.clear();
	}
	// A phone that missed an update asks for the score again and gets the newest state.
	auto ev = eventFromJson(rp::test::loadJsonFile("examples/sample-event.json"));
	MatchEngine engine(ev->findMatch("m1")->setup());
	engine.apply(Action::point(TeamId::B));
	f.server.publishState(overlayState(*ev, engine, Visibility{}));
	REQUIRE(in.waitMessage("\"rev\":2"));
	{
		std::lock_guard<std::mutex> lk(in.mu);
		in.messages.clear();
	}
	ws->sendText(R"({"type":"sync"})");
	REQUIRE(in.waitMessage("\"rev\":2"));
	CHECK(f.actionCount() == 0); // neither message is an action
	ws->stop();
}
