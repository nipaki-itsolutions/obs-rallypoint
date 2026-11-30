#include "vendor.hpp"

#include "controller.hpp"

#include <obs-module.h>
#include <obs-websocket-api.h>

#include <QMetaObject>
#include <QThread>

namespace rp {

Vendor::Vendor(Controller *controller) : c_(controller) {}

Vendor::~Vendor() = default;

void Vendor::shutdown()
{
	if (!vendor_)
		return;
	for (const auto &r : requests_)
		obs_websocket_vendor_unregister_request(vendor_, r->name.c_str());
	vendor_ = nullptr;
}

bool Vendor::registerVendor()
{
	vendor_ = obs_websocket_register_vendor("rallypoint");
	if (!vendor_) {
		blog(LOG_INFO, "[rallypoint] obs-websocket not available; vendor requests disabled");
		return false;
	}
	const std::pair<const char *, const char *> names[] = {
		{"Point", "point"},           {"RemovePoint", "removePoint"},     {"SetServe", "setServe"},
		{"Timeout", "timeout"},       {"EndSet", "endSet"},               {"Undo", "undo"},
		{"SwapSides", "swapSides"},   {"LoadNextMatch", "loadNextMatch"}, {"SetVisible", "setVisible"},
		{"SetScale", "setScale"},     {"SetTheme", "setTheme"},           {"GetState", "getState"},
		{"SetServer", "setServer"},   {"CancelTimeout", "cancelTimeout"},
	};
	for (const auto &n : names) {
		auto r = std::make_unique<Request>(Request{this, n.first, n.second});
		if (!obs_websocket_vendor_register_request(
			    vendor_, n.first,
			    [](obs_data_t *req, obs_data_t *res, void *priv) { onRequest(req, res, priv); }, r.get()))
			blog(LOG_WARNING, "[rallypoint] could not register vendor request %s", n.first);
		requests_.push_back(std::move(r));
	}
	blog(LOG_INFO, "[rallypoint] obs-websocket vendor 'rallypoint' registered");
	return true;
}

void Vendor::emitState(const QString &stateJson)
{
	const std::string s = stateJson.toStdString();
	{
		std::lock_guard<std::mutex> lk(mu_);
		lastState_ = s;
	}
	if (!vendor_)
		return;
	obs_data_t *data = obs_data_create();
	obs_data_t *state = obs_data_create_from_json(s.c_str());
	obs_data_set_obj(data, "state", state);
	obs_websocket_vendor_emit_event(vendor_, "StateChanged", data);
	obs_data_release(state);
	obs_data_release(data);
}

// Runs on obs-websocket's thread. Actions are executed on the UI thread (blocking until
// done) so the response carries the real result; GetState reads the cached state.
void Vendor::onRequest(void *requestData, void *responseData, void *priv)
{
	auto *req = static_cast<obs_data_t *>(requestData);
	auto *res = static_cast<obs_data_t *>(responseData);
	auto *r = static_cast<Request *>(priv);
	Vendor *self = r->self;

	if (r->action == "getState") {
		std::string state;
		{
			std::lock_guard<std::mutex> lk(self->mu_);
			state = self->lastState_;
		}
		obs_data_t *st = obs_data_create_from_json(state.empty() ? "{}" : state.c_str());
		obs_data_set_obj(res, "state", st);
		obs_data_release(st);
		obs_data_set_bool(res, "success", true);
		return;
	}

	const char *json = req ? obs_data_get_json(req) : "{}";
	auto parsed = Json::parse(json ? json : "{}");
	Json msg = parsed && parsed->isObject() ? *parsed : Json::object();
	msg.set("type", "action");
	msg.set("action", r->action);

	QPointer<Controller> c = self->c_;
	bool ok = false;
	QString why = QStringLiteral("Rallypoint is not ready");
	auto run = [&]() {
		if (!c)
			return;
		// Stream Deck users think in court sides: accept "side": "left"|"right" as well as "team".
		const std::string side = msg["side"].asString();
		if (!msg.contains("team") && (side == "left" || side == "right"))
			msg.set("team", str(c->teamAt(side == "left" ? Side::Left : Side::Right)));
		ok = c->handleRemote(msg, &why);
	};
	if (c && QThread::currentThread() == c->thread())
		run();
	else if (c)
		QMetaObject::invokeMethod(c.data(), run, Qt::BlockingQueuedConnection);

	obs_data_set_bool(res, "success", ok);
	if (!ok)
		obs_data_set_string(res, "error", why.toUtf8().constData());
}

} // namespace rp
