// JSON <-> model conversion. Readers are lenient: missing or wrong-typed fields
// fall back to defaults and values are clamped to schema ranges, so a hand-edited
// file can never put the engine into an impossible state.
#pragma once

#include "event.hpp"
#include "json.hpp"

#include <optional>
#include <string>

namespace rp {

Json toJson(const Rules &r);
Rules rulesFromJson(const Json &j, const Rules &defaults = Rules{});

Json toJson(const Score &s);
Score scoreFromJson(const Json &j);

Json toJson(const MatchState &s);
MatchState matchStateFromJson(const Json &j, const Rules &rules);

Json toJson(const LogEntry &e);
LogEntry logEntryFromJson(const Json &j, const std::string &matchId);

Json toJson(const Player &p);
std::optional<Player> playerFromJson(const Json &j);
Json toJson(const Team &t);
Team teamFromJson(const Json &j);

Json toJson(const Settings &s);
Settings settingsFromJson(const Json &j);

Json toJson(const MatchRecord &m);
MatchRecord matchFromJson(const Json &j);

Json toJson(const Event &e);
// Returns nullopt (with a message) if the document isn't a Rallypoint event file.
std::optional<Event> eventFromJson(const Json &j, std::string *error = nullptr);

// WebSocket / vendor action message: { "action": "point", "team": "A" }.
// LoadMatch and session-level actions are handled by the session, not here.
std::optional<Action> actionFromJson(const Json &j);

} // namespace rp
