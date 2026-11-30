// Rallypoint core types. Pure C++17: no Qt, no OBS.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rp {

enum class TeamId : std::uint8_t { A = 0, B = 1 };

constexpr TeamId other(TeamId t) noexcept { return t == TeamId::A ? TeamId::B : TeamId::A; }
constexpr const char *str(TeamId t) noexcept { return t == TeamId::A ? "A" : "B"; }
inline bool parseTeam(std::string_view s, TeamId &out) noexcept
{
	if (s == "A") { out = TeamId::A; return true; }
	if (s == "B") { out = TeamId::B; return true; }
	return false;
}

template<class T> struct PerTeam {
	T a{};
	T b{};
	T &operator[](TeamId t) noexcept { return t == TeamId::A ? a : b; }
	const T &operator[](TeamId t) const noexcept { return t == TeamId::A ? a : b; }
	bool operator==(const PerTeam &o) const { return a == o.a && b == o.b; }
	bool operator!=(const PerTeam &o) const { return !(*this == o); }
};

using Score = PerTeam<int>;

// A roster entry. Both parts are optional, but an entry has at least one of them.
struct Player {
	int number = -1;  // 0..99, -1 = no number
	std::string name; // may be empty
	bool empty() const noexcept { return number < 0 && name.empty(); }
	bool operator==(const Player &o) const { return number == o.number && name == o.name; }
	bool operator!=(const Player &o) const { return !(*this == o); }
	// "#7 SANTOS", "#7" or "SANTOS".
	std::string label() const
	{
		std::string s = number >= 0 ? "#" + std::to_string(number) : std::string();
		if (!name.empty())
			s += (s.empty() ? "" : " ") + name;
		return s;
	}
};

enum class Preset : std::uint8_t { Indoor, Beach, Custom };

struct Rules {
	Preset preset = Preset::Indoor;
	int bestOf = 5;                       // 1, 3 or 5
	int points = 25;                      // points per set
	int decider = 15;                     // points in the deciding set (bestOf > 1)
	bool winBy2 = true;
	std::optional<int> cap;               // optional point cap (first to cap wins)
	int timeouts = 2;                     // per team per set
	std::optional<int> switchEvery;       // combined points between court changes (non-deciding sets)
	std::optional<int> switchEveryDecider;// same, deciding set
	std::optional<int> switchAtInDecider; // indoor: change when the leader reaches N in the deciding set
	int timeoutSeconds = 30;
	std::optional<int> technicalTimeoutAt;// combined points that trigger a TTO in non-deciding sets
	bool switchAfterEachSet = true;       // change courts after every set except before the decider
	int playersOnCourt = 6;               // serving rotation length: 6 indoor, 2 beach

	int setsToWin() const noexcept { return bestOf / 2 + 1; }
	bool isDecidingSet(int set) const noexcept { return bestOf > 1 && set == bestOf; }
	int targetFor(int set) const noexcept { return isDecidingSet(set) ? decider : points; }
};

Rules indoorRules();
Rules beachRules();
// Clamp values into the ranges the event schema allows. Returns false if anything was changed.
bool sanitizeRules(Rules &r);

enum class StatusKind : std::uint8_t { None, SetPoint, MatchPoint, SetWon, MatchWon };

struct Status {
	StatusKind kind = StatusKind::None;
	std::optional<TeamId> team;
	bool operator==(const Status &o) const { return kind == o.kind && team == o.team; }
	bool operator!=(const Status &o) const { return !(*this == o); }
};

const char *str(StatusKind k) noexcept;

// Everything that changes while a match is scored. Copied whole into undo snapshots.
struct MatchState {
	int set = 1;
	Score points;
	Score sets;
	std::vector<Score> history; // finished sets
	TeamId serve = TeamId::A;
	TeamId firstServeOfSet = TeamId::A;
	Score timeoutsUsed;
	TeamId leftTeam = TeamId::A;
	bool tossNeeded = false;
	bool switchDue = false;
	bool finished = false;
	bool deciderSwitchDone = false; // the "leader reaches 8" change already happened this set
	Status status;
	// Serving rotation (optional: empty when a team has no roster). serverIndex = position in
	// serveOrder of the team's current/last server, -1 = hasn't served yet this set.
	PerTeam<std::vector<Player>> serveOrder;
	PerTeam<int> serverIndex{-1, -1};

	std::optional<Player> server(TeamId t) const
	{
		const auto &order = serveOrder[t];
		const int i = serverIndex[t];
		if (i < 0 || i >= static_cast<int>(order.size()))
			return std::nullopt;
		return order[static_cast<std::size_t>(i)];
	}

	bool started() const noexcept { return set > 1 || points.a > 0 || points.b > 0 || finished; }
};

// Static facts about the loaded match that the engine needs (rules, names for log text).
struct MatchInfo {
	std::string id;
	Rules rules;
	PerTeam<std::string> names{"A", "B"};
	PerTeam<std::vector<Player>> roster; // optional; order = serving order of the starting lineup
};

struct MatchSetup {
	MatchInfo info;
	MatchState state;
};

enum class ActionType : std::uint8_t {
	Point,
	RemovePoint,
	SetServe,
	Timeout,
	EndSet,
	ResetMatch,
	SwapSides,
	LoadMatch,
	Undo,
	SetServer,     // pick the serving player (override / substitution)
	CancelTimeout, // give a team's timeout back (taken by mistake); undoable like any action
};

const char *str(ActionType t) noexcept;
bool parseActionType(std::string_view s, ActionType &out) noexcept;

struct Action {
	ActionType type = ActionType::Point;
	TeamId team = TeamId::A;   // Point, RemovePoint, SetServe, Timeout
	std::optional<TeamId> left; // SetServe at a toss: which team starts on the left
	std::string matchId;        // LoadMatch
	std::optional<MatchSetup> load; // LoadMatch: the match to switch to (filled in by the session)
	std::optional<Player> player;   // SetServer

	static Action point(TeamId t) { Action a; a.type = ActionType::Point; a.team = t; return a; }
	static Action removePoint(TeamId t) { Action a; a.type = ActionType::RemovePoint; a.team = t; return a; }
	static Action setServe(TeamId t, std::optional<TeamId> left = std::nullopt)
	{
		Action a; a.type = ActionType::SetServe; a.team = t; a.left = left; return a;
	}
	static Action timeout(TeamId t) { Action a; a.type = ActionType::Timeout; a.team = t; return a; }
	static Action cancelTimeout(TeamId t) { Action a; a.type = ActionType::CancelTimeout; a.team = t; return a; }
	static Action endSet() { Action a; a.type = ActionType::EndSet; return a; }
	static Action resetMatch() { Action a; a.type = ActionType::ResetMatch; return a; }
	static Action swapSides() { Action a; a.type = ActionType::SwapSides; return a; }
	static Action undo() { Action a; a.type = ActionType::Undo; return a; }
	static Action setServer(TeamId t, Player p) { Action a; a.type = ActionType::SetServer; a.team = t; a.player = std::move(p); return a; }
	static Action loadMatch(MatchSetup m)
	{
		Action a; a.type = ActionType::LoadMatch; a.matchId = m.info.id; a.load = std::move(m); return a;
	}
};

enum class Reject : std::uint8_t {
	None,
	MatchFinished,
	TossNeeded,
	TimeoutLimit,
	BelowZero,
	SetTied,
	NothingToUndo,
	BadMatch,
	NoTimeoutToCancel,
};

const char *str(Reject r) noexcept;

enum class EventName : std::uint8_t { PointBanner, SetWon, MatchWon, TimeoutStarted, TechnicalTimeout, CourtChange, TimeoutCancelled };

const char *str(EventName e) noexcept;

struct EngineEvent {
	EventName name;
	std::optional<TeamId> team;
	int set = 0;
	int seconds = 0;          // TimeoutStarted / TechnicalTimeout countdown
	StatusKind banner = StatusKind::None; // PointBanner: SetPoint or MatchPoint
	bool courtChange = false; // TechnicalTimeout coinciding with a court change
};

enum class LogKind : std::uint8_t { Point, Set, Match, Timeout, Fix, Undo, Load };

const char *str(LogKind k) noexcept;
bool parseLogKind(std::string_view s, LogKind &out) noexcept;

struct LogEntry {
	double t = 0;          // stream/recording seconds, or seconds since session start
	std::string wall;      // ISO-8601 UTC wall clock
	LogKind kind = LogKind::Point;
	std::string text;
	std::string score;     // "24-22" (A-B) after the action
	std::string matchId;
	std::optional<ActionType> action; // absent for imported entries
	std::optional<TeamId> team;
	bool undone = false;
};

struct Result {
	bool ok = false;
	Reject reason = Reject::None;
	std::vector<EngineEvent> events;
	explicit operator bool() const noexcept { return ok; }
};

} // namespace rp
