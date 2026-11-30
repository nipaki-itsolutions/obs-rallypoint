// Controller: the plugin's single owner of the Session. Lives on the Qt UI thread.
// Dock, dialogs, hotkeys (via queued calls), and later the server and obs-websocket
// all go through here, so every score change still ends in MatchEngine::apply().
#pragma once

#include "model/overlay_state.hpp"
#include "persist/autosaver.hpp"
#include "persist/event_package.hpp"
#include "persist/session.hpp"
#include "server/overlay_server.hpp"

#include <QObject>
#include <QString>
#include <QStringList>

#include <filesystem>
#include <functional>
#include <atomic>
#include <memory>
#include <thread>

namespace rp {

enum class Side { Left, Right };

class Controller : public QObject {
	Q_OBJECT

public:
	explicit Controller(QObject *parent = nullptr);
	~Controller() override;

	// Opens the event file (creates a default one if missing). On failure the
	// controller keeps working on an in-memory event and `error` says why.
	bool open(const std::filesystem::path &eventFile, QString *error = nullptr);

	Session &session() { return *session_; }
	const Session &session() const { return *session_; }
	const MatchState &state() const { return session_->engine().state(); }
	const MatchInfo &info() const { return session_->engine().info(); }

	// --- Scoring (all undoable, all autosaved) -------------------------------
	Result apply(const Action &action);
	Result applySide(ActionType type, Side side); // hotkeys: left/right follow court sides
	Result loadNextMatch();
	Result loadMatch(const QString &id);
	bool editEvent(const std::function<void(Event &)> &edit);

	TeamId teamAt(Side side) const;

	// --- Graphics -------------------------------------------------------------
	const Visibility &visibility() const { return vis_; }
	void setVisible(const QString &key, bool visible);
	// Server tag auto-hide: 0 = always shown, otherwise 3..30 s after each server change.
	void setServerTagSeconds(int seconds);
	// Event logo size (0.5 .. 2.0, step 0.05), independent of the scoreboard size.
	void setLogoScale(double scale);
	// Explicit request to show the server tag (turns the Server tag switch on if it was off).
	void showServerTag();
	// Quick hide: takes the tag off now (the Server tag switch stays on).
	void hideServerTag();
	void toggleOnAir();
	void setScale(double scale); // clamped to 0.5..1.5, step 0.05
	void stepScale(int deltaPercent);
	void setTheme(const QString &id);
	void setView(const QString &view);
	// Scene-aware visibility: the frontend calls this on every scene change. Graphics are
	// hidden on scenes listed in settings.hideOnScenes without touching the ON AIR toggle.
	void setCurrentScene(const QString &name);
	bool hiddenByScene() const { return sceneHidden_; }

	// --- Dock state -----------------------------------------------------------
	bool locked() const { return locked_; }
	void setLocked(bool locked);
	int lastTab() const { return lastTab_; }
	void setLastTab(int tab);
	bool technicalTimeoutActive() const { return ttoActive_; }

	// Resume prompt after a crash / restart. Asked once by the dock.
	bool resumePending() const { return session_ && session_->resumeAvailable(); }
	void resolveResume(bool resume);

	// --- Event export / import (whole event in one .rallypoint file) ----------
	// File work runs on a worker thread; results arrive as signals. One job at a time.
	bool ioBusy() const { return ioBusy_; }
	void exportEvent(const QString &file);
	// Step 1: read + check the file. Emits importReady (then ask the user) or importFinished(false).
	void prepareImport(const QString &file);
	// Step 2, after the user agreed: back up the current event, then switch to the imported one.
	void confirmImport();
	void cancelImport();

	void flush();
	// OBS is exiting: stop the server and write everything to disk. Idempotent.
	void shutdown();

	// --- Overlay server ---------------------------------------------------------
	// (Re)starts the local server with the current phone-scoring settings.
	bool startServer(QString *error = nullptr);
	bool serverRunning() const { return server_.running(); }
	int serverPort() const { return server_.port(); }
	QString overlayUrl(const QString &view) const;
	// LAN URL of the phone scoring page, or empty when phone scoring is off.
	QString phoneUrl() const;
	// Every phone address worth trying, best first (the PC's main network; virtual adapters left out).
	QStringList phoneUrls() const;
	// True when overlays were connected and all of them dropped (dock shows the red bar).
	bool overlayLost() const { return overlayLost_; }

	// Remote control (WebSocket / obs-websocket vendor): same actions as the API.
	// Returns false (and a reason) if the request is malformed or rejected.
	bool handleRemote(const Json &msg, QString *why = nullptr);
	Json currentState() const;

	static QString rejectText(Reject r);

signals:
	void stateChanged();       // score, serve, sides, log, queue — anything in the session
	void graphicsChanged();    // visibility, scale, theme
	void dockStateChanged();   // lock
	void rejected(const QString &why);
	void engineEvent(int name, int team); // EventName / TeamId (or -1)
	void saveFailed(const QString &message);
	void serverStatusChanged();
	void published(const QString &stateJson); // compact state, for the obs-websocket vendor event
	void exportFinished(bool ok, const QString &message);
	void importReady(const QString &title, int matches, int logos, bool phoneScoringWasOn);
	void importFinished(bool ok, const QString &message);

private:
	void afterAccepted(const Result &r);
	Autosaver::ErrorFn saveErrorHandler();
	void adoptSession(std::unique_ptr<Session> s);
	// Runs `work` on the I/O thread, then the function it returns on the UI thread
	// (skipped once OBS is exiting). Returns false if a job is already running.
	bool runIo(std::function<std::function<void()>()> work);
	void joinIo();
	void loadPrefs();
	void savePrefs();
	MatchEngine::Clock makeClock();
	void publish();
	void publishEngineEvents(const Result &r);

	std::unique_ptr<Session> session_;
	std::unique_ptr<Autosaver> prefsSaver_;
	Visibility vis_;
	bool locked_ = false;
	int lastTab_ = 0;
	bool ttoActive_ = false;
	QString currentScene_;
	bool sceneHidden_ = false;
	OverlayServer server_;
	int peakOverlays_ = 0;
	bool overlayLost_ = false;
	std::string serverSignature_; // phone settings the server was started with
	std::thread io_;
	std::atomic<bool> ioBusy_{false};
	bool shuttingDown_ = false;
	std::shared_ptr<EventPackage> pendingImport_;
};

} // namespace rp
