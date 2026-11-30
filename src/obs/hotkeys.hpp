// Frontend hotkeys (docs/API.md §4). Unbound by default; bindings are saved in the
// plugin's config. Callbacks fire on OBS's hotkey thread and are queued to the UI thread.
// Hotkeys ignore the dock's Lock (it only guards against accidental mouse clicks).
#pragma once

#include <obs.h>

#include <QPointer>

#include <functional>
#include <memory>
#include <vector>

namespace rp {

class Controller;

class Hotkeys {
public:
	explicit Hotkeys(Controller *controller);
	~Hotkeys();
	Hotkeys(const Hotkeys &) = delete;
	Hotkeys &operator=(const Hotkeys &) = delete;

	void save() const;

private:
	struct Entry {
		const char *id;
		std::function<void(Controller &)> fn;
		QPointer<Controller> controller;
		obs_hotkey_id hotkey = OBS_INVALID_HOTKEY_ID;
	};
	static void onHotkey(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed);

	std::vector<std::unique_ptr<Entry>> entries_;
};

} // namespace rp
