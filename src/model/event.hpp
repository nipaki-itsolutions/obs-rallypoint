// Event file model (schema/event.schema.json, formatVersion 1).
#pragma once

#include "../core/types.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace rp {

struct Team {
	std::string name;
	std::string shortName;
	std::string subtitle;
	std::array<std::string, 2> colors{"#e0463c", "#ffffff"}; // [main, second]
	std::vector<std::string> logos;                           // relative to the event folder, max 2
	std::vector<Player> players; // optional roster; order = serving order of the starting lineup
};

struct EventLogo {
	std::string file; // relative to the event folder, e.g. assets/event-1.png
	char side = 'L';  // 'L' or 'R'
};

struct PhoneScoring {
	bool enabled = false; // off by default: no LAN port unless the user turns it on
	std::string pin;
};

struct Settings {
	std::string theme = "broadcast-dark";
	std::optional<std::string> customThemePath;
	std::string view = "side"; // side | endline
	double scale = 1.0;        // 0.5 .. 1.5
	std::string logoPlacement = "both";
	std::string logoLayout = "corners";
	std::string corner = "top-right";
	int rotateSeconds = 10;
	std::string animation = "slide-flip";
	double safeArea = 0.05;
	std::vector<std::string> hideOnScenes;
	PhoneScoring phoneScoring;
	bool followCourtChanges = true;
};

enum class MatchStatus { Draft, Ready, Live, Finished };
const char *str(MatchStatus s) noexcept;

struct MatchRecord {
	std::string id;
	std::string round;
	std::string time;
	bool useEventLogos = true;
	bool showUpNext = true;
	Rules rules = indoorRules();
	PerTeam<Team> teams;
	MatchStatus status = MatchStatus::Ready;
	std::optional<MatchState> score; // absent until the match is first loaded
	std::vector<LogEntry> log;

	MatchSetup setup() const; // info + state, ready for MatchEngine
};

struct Event {
	int formatVersion = 1;
	std::string title;
	std::vector<EventLogo> logos; // max 4
	std::optional<Rules> defaultRules;
	Settings settings;
	std::vector<MatchRecord> matches;
	std::string currentMatchId;

	MatchRecord *findMatch(const std::string &id);
	const MatchRecord *findMatch(const std::string &id) const;
	// The first match after the current one that is not finished; nullptr if none.
	const MatchRecord *nextMatch() const;
	// A live, unfinished, started match — what "Resume match?" offers after a crash or restart.
	const MatchRecord *resumableMatch() const;
};

Event makeDefaultEvent();

// Roster editor text, one player per line: "7 Santos", "#12", "Cruz" (number and name optional).
std::vector<Player> parseRoster(const std::string &text);
std::string formatRoster(const std::vector<Player> &players);

// Queue editor result → live event. Takes order and editable fields (round, time,
// rules, teams, flags) from `edited`; keeps score, log and live/finished status of
// matches that already exist. Not-started matches become Ready when both team names
// are filled, Draft otherwise. The current match is always kept, even if missing.
void mergeQueue(Event &live, const std::vector<MatchRecord> &edited);

// A fresh id ("m<n>") not used by any match in the event.
std::string newMatchId(const Event &e);

} // namespace rp
