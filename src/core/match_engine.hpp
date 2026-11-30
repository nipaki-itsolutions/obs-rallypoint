// MatchEngine: the only place where score changes happen.
// Every state change goes through apply(Action). Every accepted action is logged
// and (except Undo) pushes a snapshot so it can be undone. Undo never deletes
// log entries: it marks the undone entry and appends an "undo" entry.
#pragma once

#include "types.hpp"

#include <cstddef>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace rp {

struct LogTime {
	double t = 0;
	std::string wall;
};

// Log line templates. Placeholders: {team} {set} {n} {max}.
// English defaults; the OBS layer replaces them with obs_module_text() strings.
struct LogTexts {
	std::string point = "Point {team}";
	std::string pointCourtChange = "Point {team} · teams change courts";
	std::string pointTechnicalTimeout = "Point {team} · technical time-out";
	std::string removePoint = "Point removed from {team}";
	std::string setWon = "Set {set} won by {team}";
	std::string setEndedManually = "Set {set} ended manually";
	std::string matchWon = "Match won by {team}";
	std::string timeout = "Timeout {team} ({n} of {max})";
	std::string cancelTimeout = "Timeout cancelled: {team} ({n} of {max} used)";
	std::string serve = "Serve {team}";
	std::string toss = "Toss: {team} serves first";
	std::string swapSides = "Teams swapped sides";
	std::string reset = "Match reset";
	std::string load = "Match loaded: {team}"; // {team} = "ALPHA vs BRAVO"
	std::string undo = "Undo";
	std::string server = "Server {team}: {player}"; // {player} = "#7 SANTOS"
};

// Current time as ISO-8601 UTC, e.g. 2026-11-28T10:00:00Z.
std::string isoUtcNow();

std::string formatLogText(const std::string &tmpl, const std::string &team, int set, int n, int max);

class MatchEngine {
public:
	using Clock = std::function<LogTime()>;

	static constexpr std::size_t kUndoDepth = 500;

	MatchEngine();
	explicit MatchEngine(MatchSetup setup, std::vector<LogEntry> log = {});

	Result apply(const Action &action);

	const MatchInfo &info() const noexcept { return info_; }
	const MatchState &state() const noexcept { return state_; }
	const std::vector<LogEntry> &log() const noexcept { return log_; }
	std::size_t undoDepth() const noexcept { return undo_.size(); }
	bool canUndo() const noexcept { return !undo_.empty(); }

	void setClock(Clock c) { clock_ = std::move(c); }
	void setLogTexts(LogTexts t) { texts_ = std::move(t); }
	// When on (default), the engine flips leftTeam whenever the rules say teams change courts.
	void setFollowCourtChanges(bool on) noexcept { followCourtChanges_ = on; }
	bool followCourtChanges() const noexcept { return followCourtChanges_; }

	// Replace the whole session (used when restoring from disk). Clears undo history.
	void reset(MatchSetup setup, std::vector<LogEntry> log = {});
	// Edit names/rules of a match (queue editor) without touching the score or undo
	// history. Snapshots of the same match get the new info too, so undo won't revert it.
	void updateInfo(const MatchInfo &info);

	static MatchState initialState(TeamId firstServe = TeamId::A, TeamId leftTeam = TeamId::A);
	static bool setWonBy(const Rules &r, int set, const Score &p, TeamId &winner);
	static Status computeStatus(const Rules &r, const MatchState &s);

private:
	struct Snapshot {
		MatchInfo info;
		MatchState state;
		std::size_t logIndex;
	};

	Result applyPoint(TeamId t);
	Result applyRemovePoint(TeamId t);
	Result applySetServe(TeamId t, std::optional<TeamId> left);
	Result applyTimeout(TeamId t);
	Result applyCancelTimeout(TeamId t);
	Result applyEndSet();
	Result applyReset();
	Result applySwap();
	Result applyLoad(const Action &a);
	Result applyUndo();
	Result applySetServer(TeamId t, const Player &p);

	// Records the current set as won by `winner` and starts the next set (or ends the match).
	void finishSet(TeamId winner, Result &res);
	void pushSnapshot();
	// Server per team (no-op for teams without a roster). There is no automatic rotation:
	// points never change a team's server; only SetServer (the dock's Server picker) does.
	void initServeOrder(); // empty orders <- first playersOnCourt roster entries; server defaults to the first
	void addLog(LogKind kind, std::string text, std::optional<ActionType> action, std::optional<TeamId> team,
		    std::string score);
	std::string scoreString() const;
	std::string name(TeamId t) const { return info_.names[t]; }
	void updateStatus(Result *res);

	MatchInfo info_;
	MatchState state_;
	std::vector<LogEntry> log_;
	std::deque<Snapshot> undo_;
	Clock clock_;
	LogTexts texts_;
	bool followCourtChanges_ = true;
};

} // namespace rp
