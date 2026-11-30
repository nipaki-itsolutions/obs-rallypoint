#include "hotkeys.hpp"

#include "controller.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <QMetaObject>

#include <string>

namespace rp {

namespace {

std::string hotkeysPath()
{
	char *p = obs_module_config_path("hotkeys.json");
	std::string out = p ? p : "hotkeys.json";
	bfree(p);
	return out;
}

} // namespace

Hotkeys::Hotkeys(Controller *controller)
{
	struct Def {
		const char *id;
		const char *textKey;
		std::function<void(Controller &)> fn;
	};
	const Def defs[] = {
		{"rallypoint.point_left", "Hotkey.PointLeft", [](Controller &c) { c.applySide(ActionType::Point, Side::Left); }},
		{"rallypoint.point_right", "Hotkey.PointRight", [](Controller &c) { c.applySide(ActionType::Point, Side::Right); }},
		{"rallypoint.remove_left", "Hotkey.RemoveLeft", [](Controller &c) { c.applySide(ActionType::RemovePoint, Side::Left); }},
		{"rallypoint.remove_right", "Hotkey.RemoveRight", [](Controller &c) { c.applySide(ActionType::RemovePoint, Side::Right); }},
		{"rallypoint.serve_left", "Hotkey.ServeLeft", [](Controller &c) { c.applySide(ActionType::SetServe, Side::Left); }},
		{"rallypoint.serve_right", "Hotkey.ServeRight", [](Controller &c) { c.applySide(ActionType::SetServe, Side::Right); }},
		{"rallypoint.timeout_left", "Hotkey.TimeoutLeft", [](Controller &c) { c.applySide(ActionType::Timeout, Side::Left); }},
		{"rallypoint.timeout_right", "Hotkey.TimeoutRight", [](Controller &c) { c.applySide(ActionType::Timeout, Side::Right); }},
		{"rallypoint.cancel_timeout_left", "Hotkey.CancelTimeoutLeft", [](Controller &c) { c.applySide(ActionType::CancelTimeout, Side::Left); }},
		{"rallypoint.cancel_timeout_right", "Hotkey.CancelTimeoutRight", [](Controller &c) { c.applySide(ActionType::CancelTimeout, Side::Right); }},
		{"rallypoint.undo", "Hotkey.Undo", [](Controller &c) { c.apply(Action::undo()); }},
		{"rallypoint.swap", "Hotkey.Swap", [](Controller &c) { c.apply(Action::swapSides()); }},
		{"rallypoint.toggle_onair", "Hotkey.ToggleOnAir", [](Controller &c) { c.toggleOnAir(); }},
		{"rallypoint.show_server_tag", "Hotkey.ShowServerTag", [](Controller &c) { c.showServerTag(); }},
		{"rallypoint.hide_server_tag", "Hotkey.HideServerTag", [](Controller &c) { c.hideServerTag(); }},
		{"rallypoint.toggle_server_tag", "Hotkey.ToggleServerTag",
		 [](Controller &c) { c.setVisible("serverTag", !c.visibility().serverTag); }},
		{"rallypoint.toggle_full", "Hotkey.ToggleFull",
		 [](Controller &c) { c.setVisible("fullScoreboard", !c.visibility().fullScoreboard); }},
		{"rallypoint.scale_up", "Hotkey.ScaleUp", [](Controller &c) { c.stepScale(10); }},
		{"rallypoint.scale_down", "Hotkey.ScaleDown", [](Controller &c) { c.stepScale(-10); }},
		{"rallypoint.next_match", "Hotkey.NextMatch", [](Controller &c) { c.loadNextMatch(); }},
	};

	obs_data_t *saved = obs_data_create_from_json_file_safe(hotkeysPath().c_str(), "bak");
	for (const Def &d : defs) {
		auto e = std::make_unique<Entry>();
		e->id = d.id;
		e->fn = d.fn;
		e->controller = controller;
		e->hotkey = obs_hotkey_register_frontend(d.id, obs_module_text(d.textKey), &Hotkeys::onHotkey, e.get());
		if (saved) {
			obs_data_array_t *arr = obs_data_get_array(saved, d.id);
			if (arr) {
				obs_hotkey_load(e->hotkey, arr);
				obs_data_array_release(arr);
			}
		}
		entries_.push_back(std::move(e));
	}
	obs_data_release(saved);
}

Hotkeys::~Hotkeys()
{
	for (auto &e : entries_)
		if (e->hotkey != OBS_INVALID_HOTKEY_ID)
			obs_hotkey_unregister(e->hotkey);
}

void Hotkeys::save() const
{
	obs_data_t *d = obs_data_create();
	for (const auto &e : entries_) {
		obs_data_array_t *arr = obs_hotkey_save(e->hotkey);
		obs_data_set_array(d, e->id, arr);
		obs_data_array_release(arr);
	}
	const std::string path = hotkeysPath();
	obs_data_save_json_safe(d, path.c_str(), "tmp", "bak");
	obs_data_release(d);
}

void Hotkeys::onHotkey(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed)
		return;
	auto *e = static_cast<Entry *>(data);
	QPointer<Controller> c = e->controller;
	if (!c)
		return;
	auto fn = e->fn;
	QMetaObject::invokeMethod(
		c.data(),
		[c, fn]() {
			if (c)
				fn(*c);
		},
		Qt::QueuedConnection);
}

} // namespace rp
