// Session: one open event file + the engine scoring its current match + autosave.
//
// Threading: a Session is owned and called by one thread (the OBS UI thread).
// Disk writes happen on the Autosaver's worker thread. Other threads (server,
// obs-websocket) must marshal their Actions to the owning thread.
#pragma once

#include "../core/match_engine.hpp"
#include "../model/event.hpp"
#include "autosaver.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace rp {

class Session {
public:
	// Opens (or, if missing, creates) an event file. Reads from disk: call off the UI
	// thread, or at startup before the dock is shown. Returns nullptr on a corrupt file
	// (the file is left untouched so nothing is lost).
	static std::unique_ptr<Session> open(const std::filesystem::path &eventFile, std::string *error = nullptr,
					     Autosaver::ErrorFn onSaveError = {});
	// Starts a session on an in-memory event (new event, tests).
	Session(Event event, std::filesystem::path eventFile, Autosaver::ErrorFn onSaveError = {});

	// Scoring. Handles LoadMatch by id (Action::matchId) in addition to engine actions.
	// Accepted actions are autosaved before this returns (write happens in background).
	Result apply(Action action);
	Result loadMatch(const std::string &id);
	Result loadNextMatch();

	// Queue / settings edits from dialogs. The edit is rejected (returns false) if it
	// would leave the event without its current match. Saved like any action.
	bool editEvent(const std::function<void(Event &)> &edit);

	// True if the event was reopened with a match in progress: the dock offers "Resume match".
	bool resumeAvailable() const noexcept { return resumeAvailable_; }
	void clearResumePrompt() noexcept { resumeAvailable_ = false; }

	const Event &event() const noexcept { return event_; }
	const MatchEngine &engine() const noexcept { return engine_; }
	const MatchRecord &currentMatch() const;
	const std::filesystem::path &eventFile() const noexcept { return file_; }
	std::filesystem::path eventDir() const { return file_.parent_path(); }

	void setClock(MatchEngine::Clock clock) { engine_.setClock(std::move(clock)); }
	void setLogTexts(LogTexts texts) { engine_.setLogTexts(std::move(texts)); }

	std::string serialize() const;
	void save();
	bool flush(std::chrono::milliseconds timeout = std::chrono::seconds(5)) { return saver_.flush(timeout); }

private:
	void syncFromEngine();
	void rebuildEngine();

	Event event_;
	std::filesystem::path file_;
	MatchEngine engine_;
	Autosaver saver_;
	bool resumeAvailable_ = false;
};

} // namespace rp
