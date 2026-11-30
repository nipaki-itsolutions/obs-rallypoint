// Rallypoint – Volleyball Scoreboard for OBS: module entry point.
#include "controller.hpp"
#include "hotkeys.hpp"
#include "scoreboard_source.hpp"
#include "strings.hpp"
#include "vendor.hpp"
#include "ui/score_dock.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/bmem.h>

#include <QMainWindow>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <filesystem>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-rallypoint", "en-US")

namespace {

constexpr const char *kDockId = "rallypoint-dock";

rp::Controller *g_controller = nullptr;
rp::Hotkeys *g_hotkeys = nullptr;
rp::Vendor *g_vendor = nullptr;
QPointer<rp::ui::ScoreDock> g_dock;

std::filesystem::path defaultEventFile()
{
	char *p = obs_module_config_path("events/default/event.json");
	std::filesystem::path out = p ? std::filesystem::u8path(p) : std::filesystem::path("event.json");
	bfree(p);
	return out;
}

// Program scene → scene-aware visibility (settings.hideOnScenes).
void updateScene()
{
	if (!g_controller)
		return;
	obs_source_t *scene = obs_frontend_get_current_scene();
	const char *name = scene ? obs_source_get_name(scene) : nullptr;
	g_controller->setCurrentScene(QString::fromUtf8(name ? name : ""));
	obs_source_release(scene);
}

void onFrontendEvent(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		updateScene();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		if (g_controller && g_controller->serverRunning())
			rp::setScoreboardPort(g_controller->serverPort());
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		// Saved scenes are loaded now: point our Browser Sources at the current port.
		if (g_controller && g_controller->serverRunning())
			rp::setScoreboardPort(g_controller->serverPort());
		updateScene();
		// Ask after the main window is up, from the event loop (never inside load).
		if (g_dock)
			QTimer::singleShot(0, g_dock.data(), [] {
				if (g_dock)
					g_dock->askResume();
			});
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		// Tear down while every module is still loaded; unload only frees memory.
		blog(LOG_INFO, "[rallypoint] OBS exiting: saving and stopping");
		if (g_dock)
			g_dock->closeTransientWindows();
		if (g_hotkeys)
			g_hotkeys->save();
		if (g_vendor)
			g_vendor->shutdown();
		if (g_controller)
			g_controller->shutdown();
		blog(LOG_INFO, "[rallypoint] stopped");
		break;
	default:
		break;
	}
}

} // namespace

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("Rallypoint");
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Rallypoint – volleyball scoreboard: scoring dock, overlays, match queue.";
}

bool obs_module_load(void)
{
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main) {
		blog(LOG_ERROR, "[rallypoint] no main window; is this the OBS frontend?");
		return false;
	}

	g_controller = new rp::Controller();
	QObject::connect(g_controller, &rp::Controller::serverStatusChanged, [] {
		if (g_controller && g_controller->serverRunning())
			rp::setScoreboardPort(g_controller->serverPort());
	});
	QString error;
	if (!g_controller->open(defaultEventFile(), &error))
		blog(LOG_WARNING, "[rallypoint] started on a recovery file: %s", error.toUtf8().constData());
	if (g_controller->serverRunning())
		rp::setScoreboardPort(g_controller->serverPort());

	auto *dock = new rp::ui::ScoreDock(g_controller, main);
	g_dock = dock;
	if (!obs_frontend_add_dock_by_id(kDockId, obs_module_text("Rallypoint.Dock.Title"), dock)) {
		blog(LOG_ERROR, "[rallypoint] could not register dock '%s'", kDockId);
		delete dock;
	}

	g_hotkeys = new rp::Hotkeys(g_controller);
	g_vendor = new rp::Vendor(g_controller);
	QObject::connect(g_controller, &rp::Controller::published, [](const QString &json) {
		if (g_vendor)
			g_vendor->emitState(json);
	});
	obs_frontend_add_event_callback(onFrontendEvent, nullptr);
	blog(LOG_INFO, "[rallypoint] loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	// obs-websocket registers its API in its own load, so vendors register after all loads.
	if (g_vendor)
		g_vendor->registerVendor();
}

void obs_module_unload(void)
{
	// The frontend is gone by now (no event-callback removal); EXIT already stopped
	// the server and flushed. Nothing here calls into other modules.
	delete g_vendor;
	g_vendor = nullptr;
	delete g_hotkeys;
	g_hotkeys = nullptr;
	delete g_controller; // the dock holds a QPointer and stops using it
	g_controller = nullptr;
	blog(LOG_INFO, "[rallypoint] unloaded");
}
