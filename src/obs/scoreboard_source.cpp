#include "scoreboard_source.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <atomic>
#include <string>

namespace rp {

namespace {

constexpr const char *kMarker = "rallypoint";
// Same transparent page CSS as OBS's own Browser Source default.
constexpr const char *kCss = "body { background-color: rgba(0, 0, 0, 0); margin: 0px auto; overflow: hidden; }";

std::atomic<int> g_port{0}; // 0: the first call always syncs saved sources

std::string overlayUrl(int port)
{
	// No ?view= on purpose: the overlay follows the dock's Camera view setting live.
	return "http://127.0.0.1:" + std::to_string(port) + "/overlay";
}

std::string uniqueName(const char *base)
{
	std::string name = base;
	for (int n = 2;; ++n) {
		obs_source_t *existing = obs_get_source_by_name(name.c_str());
		if (!existing)
			return name;
		obs_source_release(existing);
		name = std::string(base) + " " + std::to_string(n);
	}
}

} // namespace

QString addScoreboardToCurrentScene(int port, QString *error)
{
	obs_source_t *sceneSource = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
										: obs_frontend_get_current_scene();
	obs_scene_t *scene = sceneSource ? obs_scene_from_source(sceneSource) : nullptr;
	if (!scene) {
		obs_source_release(sceneSource);
		if (error)
			*error = QString::fromUtf8(obs_module_text("Graphics.NoScene"));
		return {};
	}

	obs_video_info ovi{};
	const bool haveVideo = obs_get_video_info(&ovi);
	obs_data_t *settings = obs_data_create();
	obs_data_set_bool(settings, "is_local_file", false);
	obs_data_set_string(settings, "url", overlayUrl(port > 0 ? port : (g_port.load() > 0 ? g_port.load() : 47290)).c_str());
	obs_data_set_int(settings, "width", haveVideo ? ovi.base_width : 1920);
	obs_data_set_int(settings, "height", haveVideo ? ovi.base_height : 1080);
	obs_data_set_string(settings, "css", kCss);
	obs_data_set_bool(settings, "shutdown", false); // keep the page (and its state) when hidden
	obs_data_set_bool(settings, "restart_when_active", false);
	// Overlay pages have no sound; route any audio through OBS so the mute below really silences it
	// (with reroute off, browser audio bypasses the mixer and can't be muted there).
	obs_data_set_bool(settings, "reroute_audio", true);
	obs_data_set_bool(settings, kMarker, true);

	const std::string name = uniqueName(obs_module_text("Source.Name"));
	obs_source_t *browser = obs_source_create("browser_source", name.c_str(), settings, nullptr);
	obs_data_release(settings);
	if (!browser) {
		obs_source_release(sceneSource);
		if (error)
			*error = QString::fromUtf8(obs_module_text("Graphics.NoBrowser"));
		return {};
	}
	obs_source_set_muted(browser, true); // muted by default; unmute in the Audio Mixer if ever wanted
	obs_scene_add(scene, browser);       // the scene item keeps its own reference
	obs_source_release(browser);
	obs_source_release(sceneSource);
	blog(LOG_INFO, "[rallypoint] added '%s' to the current scene", name.c_str());
	return QString::fromStdString(name);
}

void setScoreboardPort(int port)
{
	if (port <= 0)
		return;
	g_port = port;
	// Always walk the sources (cheap): saved scenes may load after the server started.
	obs_enum_sources(
		[](void *param, obs_source_t *src) {
			if (std::string(obs_source_get_unversioned_id(src)) != "browser_source")
				return true;
			obs_data_t *s = obs_source_get_settings(src);
			const int p = *static_cast<int *>(param);
			if (obs_data_get_bool(s, kMarker) && overlayUrl(p) != obs_data_get_string(s, "url")) {
				obs_data_t *upd = obs_data_create();
				obs_data_set_string(upd, "url", overlayUrl(p).c_str());
				obs_source_update(src, upd);
				obs_data_release(upd);
			}
			obs_data_release(s);
			return true;
		},
		&port);
}

} // namespace rp
