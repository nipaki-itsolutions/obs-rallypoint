// obs-websocket vendor "rallypoint" (docs/API.md §3) for Stream Deck, Bitfocus
// Companion and macro pads. Requests mirror the WebSocket actions; every state
// change is emitted as the vendor event "StateChanged".
#pragma once

#include <QPointer>
#include <QString>

#include <mutex>
#include <string>
#include <vector>
#include <memory>

namespace rp {

class Controller;

class Vendor {
public:
	explicit Vendor(Controller *controller);
	~Vendor();
	Vendor(const Vendor &) = delete;
	Vendor &operator=(const Vendor &) = delete;

	// Call from obs_module_post_load (obs-websocket must be loaded). False if it isn't installed.
	bool registerVendor();
	// Call at OBS_FRONTEND_EVENT_EXIT, while obs-websocket is still loaded. After this,
	// nothing calls into obs-websocket (the destructor doesn't, since by module unload
	// time obs-websocket may already be gone).
	void shutdown();
	void emitState(const QString &stateJson);

	struct Request {
		Vendor *self;
		std::string name;   // e.g. "Point"
		std::string action; // e.g. "point"
	};

private:
	static void onRequest(void *requestData, void *responseData, void *priv);

	QPointer<Controller> c_;
	void *vendor_ = nullptr;
	std::vector<std::unique_ptr<Request>> requests_;
	std::mutex mu_;
	std::string lastState_;
};

} // namespace rp
