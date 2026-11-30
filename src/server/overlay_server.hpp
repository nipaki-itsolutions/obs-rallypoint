// Local HTTP + WebSocket server for overlays (docs/API.md §1–2). Pure C++ on IXWebSocket.
//
// Binds 127.0.0.1 by default. Only when phone scoring is enabled does it bind the
// LAN (0.0.0.0), and then remote clients need the PIN to send actions.
//
// Threading: the server's own threads handle sockets. publish*() never blocks on
// sockets (a broadcaster thread sends). The action handler is called on a server
// thread — the owner must marshal it to the UI thread.
#pragma once

#include "model/json.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ix {
class HttpServer;
}

namespace rp {

struct ServerConfig {
	int port = 47290;
	int portRange = 20; // try port, port+1, … if busy
	std::filesystem::path themesDir; // data/themes
	std::filesystem::path phoneDir;  // data/phone
	std::filesystem::path eventDir;  // the event folder (assets/)
	bool phoneEnabled = false;       // LAN + PIN
	std::string pin;
};

class OverlayServer {
public:
	// `msg` is the client's JSON message ({"type":"action",...}), already authorised.
	using ActionHandler = std::function<void(const Json &msg)>;
	using ClientsHandler = std::function<void(int overlays)>;

	OverlayServer();
	~OverlayServer();
	OverlayServer(const OverlayServer &) = delete;
	OverlayServer &operator=(const OverlayServer &) = delete;

	bool start(const ServerConfig &config, std::string *error = nullptr);
	void stop();
	bool running() const { return running_; }
	int port() const { return port_; }
	std::string host() const;
	std::string overlayUrl(const std::string &view) const;

	void setActionHandler(ActionHandler h);
	void setClientsHandler(ClientsHandler h);
	void setEventDir(const std::filesystem::path &dir);

	// `stateJson` is the full state object; the server wraps it with a rev number.
	void publishState(const Json &state);
	void publishEvent(const Json &eventMessage);

	int overlayClients() const { return overlays_; }

	// Helpers exposed for tests.
	static std::string contentType(const std::filesystem::path &file);
	static bool validThemeId(const std::string &id);
	static std::map<std::string, std::string> parseQuery(const std::string &uri, std::string *path);

private:
	struct Client {
		std::string role; // "overlay" | "phone" | "control" | ""
		bool remote = false;
		bool authorised = false;
	};

	void handleWsMessage(const std::string &connId, const std::string &remoteIp, int type, const std::string &text,
			     const std::map<std::string, std::string> &openHeaders, void *socket);
	void broadcastLoop();
	void enqueue(std::string msg);
	std::string currentTheme() const;

	std::unique_ptr<ix::HttpServer> http_;
	ServerConfig cfg_;
	std::atomic<bool> running_{false};
	std::atomic<int> port_{0};
	std::atomic<int> overlays_{0};

	mutable std::mutex mu_;
	std::filesystem::path eventDir_;
	std::string lastStateMsg_;
	std::string theme_ = "broadcast-dark";
	std::uint64_t rev_ = 0;
	std::map<std::string, Client> clients_;
	ActionHandler onAction_;
	ClientsHandler onClients_;

	std::mutex qmu_;
	std::condition_variable qcv_;
	std::vector<std::string> queue_;
	bool stopBroadcast_ = false;
	std::thread broadcaster_;
};

} // namespace rp
