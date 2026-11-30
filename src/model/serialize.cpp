#include "serialize.hpp"

#include "../core/match_engine.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace rp {

namespace {

Json optInt(const std::optional<int> &v)
{
	return v ? Json(*v) : Json(nullptr);
}

// Missing key -> keep default; explicit null -> off; number -> value.
std::optional<int> readOptInt(const Json &j, const char *key, const std::optional<int> &def)
{
	const Json *v = j.find(key);
	if (!v)
		return def;
	if (v->isNull())
		return std::nullopt;
	if (v->isNumber())
		return v->asInt();
	return def;
}

int readInt(const Json &j, const char *key, int def)
{
	return j[key].asInt(def);
}

bool readBool(const Json &j, const char *key, bool def)
{
	return j[key].asBool(def);
}

std::string readEnum(const Json &j, const char *key, std::initializer_list<const char *> allowed)
{
	const std::string &v = j[key].asString();
	for (const char *a : allowed)
		if (v == a)
			return v;
	return *allowed.begin();
}

TeamId readTeam(const Json &j, const char *key, TeamId def)
{
	TeamId t = def;
	return parseTeam(j[key].asString(), t) ? t : def;
}

bool isHexColor(const std::string &s)
{
	if (s.size() != 7 || s[0] != '#')
		return false;
	return std::all_of(s.begin() + 1, s.end(), [](char c) {
		return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
	});
}

std::string truncateUtf8(std::string s, std::size_t maxChars)
{
	std::size_t chars = 0;
	for (std::size_t i = 0; i < s.size(); ++i) {
		if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
			if (chars == maxChars) {
				s.resize(i);
				break;
			}
			++chars;
		}
	}
	return s;
}

const char *presetName(Preset p)
{
	switch (p) {
	case Preset::Indoor: return "indoor";
	case Preset::Beach: return "beach";
	case Preset::Custom: return "custom";
	}
	return "custom";
}

} // namespace

// ---- Rules ---------------------------------------------------------------

Json toJson(const Rules &r)
{
	Json j = Json::object();
	j.set("preset", presetName(r.preset));
	j.set("bestOf", r.bestOf);
	j.set("points", r.points);
	j.set("decider", r.decider);
	j.set("winBy2", r.winBy2);
	j.set("cap", optInt(r.cap));
	j.set("timeouts", r.timeouts);
	j.set("switchEvery", optInt(r.switchEvery));
	j.set("switchEveryDecider", optInt(r.switchEveryDecider));
	j.set("switchAtInDecider", optInt(r.switchAtInDecider));
	j.set("timeoutSeconds", r.timeoutSeconds);
	j.set("technicalTimeoutAt", optInt(r.technicalTimeoutAt));
	j.set("switchAfterEachSet", r.switchAfterEachSet);
	j.set("playersOnCourt", r.playersOnCourt);
	return j;
}

Rules rulesFromJson(const Json &j, const Rules &defaults)
{
	Rules r = defaults;
	const std::string &p = j["preset"].asString();
	if (p == "indoor")
		r = indoorRules();
	else if (p == "beach")
		r = beachRules();
	else if (p == "custom")
		r.preset = Preset::Custom;
	// Explicit values always win over the preset, so a file stays authoritative.
	r.bestOf = readInt(j, "bestOf", r.bestOf);
	r.points = readInt(j, "points", r.points);
	r.decider = readInt(j, "decider", r.decider);
	r.winBy2 = readBool(j, "winBy2", r.winBy2);
	r.cap = readOptInt(j, "cap", r.cap);
	r.timeouts = readInt(j, "timeouts", r.timeouts);
	r.switchEvery = readOptInt(j, "switchEvery", r.switchEvery);
	r.switchEveryDecider = readOptInt(j, "switchEveryDecider", r.switchEveryDecider);
	r.switchAtInDecider = readOptInt(j, "switchAtInDecider", r.switchAtInDecider);
	r.timeoutSeconds = readInt(j, "timeoutSeconds", r.timeoutSeconds);
	r.technicalTimeoutAt = readOptInt(j, "technicalTimeoutAt", r.technicalTimeoutAt);
	r.switchAfterEachSet = readBool(j, "switchAfterEachSet", r.switchAfterEachSet);
	r.playersOnCourt = readInt(j, "playersOnCourt", r.playersOnCourt);
	sanitizeRules(r);
	return r;
}

// ---- Score / state -------------------------------------------------------

Json toJson(const Score &s)
{
	Json j = Json::object();
	j.set("A", s.a);
	j.set("B", s.b);
	return j;
}

Score scoreFromJson(const Json &j)
{
	Score s;
	s.a = std::max(0, j["A"].asInt(0));
	s.b = std::max(0, j["B"].asInt(0));
	return s;
}

Json toJson(const MatchState &s)
{
	Json j = Json::object();
	j.set("set", s.set);
	j.set("points", toJson(s.points));
	j.set("sets", toJson(s.sets));
	Json hist = Json::array();
	for (const auto &h : s.history)
		hist.push(toJson(h));
	j.set("history", std::move(hist));
	j.set("serve", str(s.serve));
	j.set("firstServeOfSet", str(s.firstServeOfSet));
	j.set("timeoutsUsed", toJson(s.timeoutsUsed));
	j.set("leftTeam", str(s.leftTeam));
	j.set("tossNeeded", s.tossNeeded);
	// Not in the v1 schema's property list (additional properties are allowed);
	// needed to restore the exact state after a crash.
	j.set("switchDue", s.switchDue);
	j.set("finished", s.finished);
	j.set("deciderSwitchDone", s.deciderSwitchDone);
	Json order = Json::object();
	for (TeamId t : {TeamId::A, TeamId::B}) {
		Json list = Json::array();
		for (const Player &p : s.serveOrder[t])
			list.push(toJson(p));
		order.set(str(t), std::move(list));
	}
	j.set("serveOrder", std::move(order));
	Json idx = Json::object();
	idx.set("A", s.serverIndex.a);
	idx.set("B", s.serverIndex.b);
	j.set("serverIndex", std::move(idx));
	return j;
}

MatchState matchStateFromJson(const Json &j, const Rules &rules)
{
	MatchState s;
	s.set = std::clamp(j["set"].asInt(1), 1, rules.bestOf);
	s.points = scoreFromJson(j["points"]);
	s.sets = scoreFromJson(j["sets"]);
	for (const Json &h : j["history"].asArray())
		s.history.push_back(scoreFromJson(h));
	s.serve = readTeam(j, "serve", TeamId::A);
	s.firstServeOfSet = readTeam(j, "firstServeOfSet", s.serve);
	s.timeoutsUsed = scoreFromJson(j["timeoutsUsed"]);
	s.timeoutsUsed.a = std::min(s.timeoutsUsed.a, rules.timeouts);
	s.timeoutsUsed.b = std::min(s.timeoutsUsed.b, rules.timeouts);
	s.leftTeam = readTeam(j, "leftTeam", TeamId::A);
	s.tossNeeded = readBool(j, "tossNeeded", false);
	s.switchDue = readBool(j, "switchDue", false);
	s.deciderSwitchDone = readBool(j, "deciderSwitchDone", false);
	for (TeamId t : {TeamId::A, TeamId::B}) {
		for (const Json &pj : j["serveOrder"][str(t)].asArray())
			if (auto p = playerFromJson(pj); p && static_cast<int>(s.serveOrder[t].size()) < 6)
				s.serveOrder[t].push_back(*p);
		const int n = static_cast<int>(s.serveOrder[t].size());
		const int i = j["serverIndex"][str(t)].asInt(-1);
		s.serverIndex[t] = (i >= 0 && i < n) ? i : -1;
	}

	const int need = rules.setsToWin();
	s.sets.a = std::min(s.sets.a, need);
	s.sets.b = std::min(s.sets.b, need);
	if (s.sets.a >= need && s.sets.b >= need) // impossible; keep the history's verdict
		s.sets.b = need - 1;
	s.finished = s.sets.a >= need || s.sets.b >= need;
	if (s.history.size() > static_cast<std::size_t>(rules.bestOf))
		s.history.resize(static_cast<std::size_t>(rules.bestOf));
	s.status = MatchEngine::computeStatus(rules, s);
	return s;
}

// ---- Log -----------------------------------------------------------------

Json toJson(const LogEntry &e)
{
	Json j = Json::object();
	j.set("t", std::round(e.t * 1000.0) / 1000.0);
	if (!e.wall.empty())
		j.set("wall", e.wall);
	j.set("kind", str(e.kind));
	j.set("text", e.text);
	j.set("score", e.score);
	if (e.action) {
		Json a = Json::object();
		a.set("type", str(*e.action));
		if (e.team)
			a.set("team", str(*e.team));
		j.set("action", std::move(a));
	}
	if (e.undone)
		j.set("undone", true);
	return j;
}

LogEntry logEntryFromJson(const Json &j, const std::string &matchId)
{
	LogEntry e;
	e.t = j["t"].asNumber(0);
	e.wall = j["wall"].asString();
	LogKind k = LogKind::Point;
	e.kind = parseLogKind(j["kind"].asString(), k) ? k : LogKind::Fix;
	e.text = j["text"].asString();
	e.score = j["score"].asString();
	e.matchId = matchId;
	e.undone = j["undone"].asBool(false);
	if (const Json *a = j.find("action")) {
		ActionType at = ActionType::Point;
		if (parseActionType((*a)["type"].asString(), at))
			e.action = at;
		TeamId t = TeamId::A;
		if (parseTeam((*a)["team"].asString(), t))
			e.team = t;
	}
	return e;
}

// ---- Team ----------------------------------------------------------------

Json toJson(const Team &t)
{
	Json j = Json::object();
	j.set("name", t.name);
	j.set("short", t.shortName);
	j.set("subtitle", t.subtitle);
	Json colors = Json::array();
	colors.push(t.colors[0]);
	colors.push(t.colors[1]);
	j.set("colors", std::move(colors));
	Json logos = Json::array();
	for (const auto &l : t.logos)
		logos.push(l);
	j.set("logos", std::move(logos));
	if (!t.players.empty()) {
		Json players = Json::array();
		for (const Player &p : t.players)
			players.push(toJson(p));
		j.set("players", std::move(players));
	}
	return j;
}

Json toJson(const Player &p)
{
	Json j = Json::object();
	if (p.number >= 0)
		j.set("number", p.number);
	if (!p.name.empty())
		j.set("name", p.name);
	return j;
}

std::optional<Player> playerFromJson(const Json &j)
{
	Player p;
	const int n = j["number"].asInt(-1);
	p.number = (n >= 0 && n <= 99) ? n : -1;
	p.name = truncateUtf8(j["name"].asString(), 24);
	if (p.empty())
		return std::nullopt;
	return p;
}

Team teamFromJson(const Json &j)
{
	Team t;
	t.name = truncateUtf8(j["name"].asString(), 24);
	t.shortName = truncateUtf8(j["short"].asString(), 3);
	t.subtitle = truncateUtf8(j["subtitle"].asString(), 48);
	const auto &colors = j["colors"].asArray();
	for (std::size_t i = 0; i < 2 && i < colors.size(); ++i)
		if (isHexColor(colors[i].asString()))
			t.colors[i] = colors[i].asString();
	for (const Json &l : j["logos"].asArray())
		if (l.isString() && !l.asString().empty() && t.logos.size() < 2)
			t.logos.push_back(l.asString());
	for (const Json &pj : j["players"].asArray())
		if (auto p = playerFromJson(pj); p && t.players.size() < 30)
			t.players.push_back(*p);
	return t;
}

// ---- Settings ------------------------------------------------------------

Json toJson(const Settings &s)
{
	Json j = Json::object();
	j.set("theme", s.theme);
	j.set("customThemePath", s.customThemePath ? Json(*s.customThemePath) : Json(nullptr));
	j.set("view", s.view);
	j.set("scale", s.scale);
	j.set("logoPlacement", s.logoPlacement);
	j.set("logoLayout", s.logoLayout);
	j.set("corner", s.corner);
	j.set("rotateSeconds", s.rotateSeconds);
	j.set("animation", s.animation);
	j.set("safeArea", s.safeArea);
	Json scenes = Json::array();
	for (const auto &sc : s.hideOnScenes)
		scenes.push(sc);
	j.set("hideOnScenes", std::move(scenes));
	Json phone = Json::object();
	phone.set("enabled", s.phoneScoring.enabled);
	phone.set("pin", s.phoneScoring.pin);
	j.set("phoneScoring", std::move(phone));
	j.set("followCourtChanges", s.followCourtChanges);
	return j;
}

Settings settingsFromJson(const Json &j)
{
	Settings s;
	s.theme = readEnum(j, "theme",
			   {"broadcast-dark", "broadcast-light", "team-colours", "minimal-bar", "arena-gold", "classic-led"});
	if (j["customThemePath"].isString())
		s.customThemePath = j["customThemePath"].asString();
	s.view = readEnum(j, "view", {"side", "endline"});
	const double scale = j["scale"].asNumber(1.0);
	s.scale = std::clamp(std::round(scale * 20.0) / 20.0, 0.5, 1.5); // step 5%
	s.logoPlacement = readEnum(j, "logoPlacement", {"both", "scorebug", "corner", "off"});
	s.logoLayout = readEnum(j, "logoLayout", {"corners", "beside", "row", "rotate", "under"});
	s.corner = readEnum(j, "corner", {"top-right", "top-left", "bottom-right", "bottom-left"});
	s.rotateSeconds = std::clamp(j["rotateSeconds"].asInt(10), 3, 120);
	s.animation = readEnum(j, "animation", {"slide-flip", "fade", "none"});
	s.safeArea = std::clamp(j["safeArea"].asNumber(0.05), 0.0, 0.1);
	for (const Json &sc : j["hideOnScenes"].asArray())
		if (sc.isString())
			s.hideOnScenes.push_back(sc.asString());
	const Json &phone = j["phoneScoring"];
	s.phoneScoring.enabled = phone["enabled"].asBool(false);
	const std::string &pin = phone["pin"].asString();
	const bool pinOk = pin.size() >= 4 && pin.size() <= 6 &&
			   std::all_of(pin.begin(), pin.end(), [](char c) { return c >= '0' && c <= '9'; });
	s.phoneScoring.pin = pinOk ? pin : std::string();
	if (!pinOk) // never enable phone scoring without a valid PIN
		s.phoneScoring.enabled = false;
	s.followCourtChanges = j["followCourtChanges"].asBool(true);
	return s;
}

// ---- Match ---------------------------------------------------------------

Json toJson(const MatchRecord &m)
{
	Json j = Json::object();
	j.set("id", m.id);
	j.set("round", m.round);
	j.set("time", m.time);
	j.set("useEventLogos", m.useEventLogos);
	j.set("showUpNext", m.showUpNext);
	j.set("rules", toJson(m.rules));
	Json teams = Json::object();
	teams.set("A", toJson(m.teams.a));
	teams.set("B", toJson(m.teams.b));
	j.set("teams", std::move(teams));
	j.set("status", str(m.status));
	if (m.score)
		j.set("score", toJson(*m.score));
	Json log = Json::array();
	for (const auto &e : m.log)
		log.push(toJson(e));
	j.set("log", std::move(log));
	return j;
}

MatchRecord matchFromJson(const Json &j)
{
	MatchRecord m;
	m.id = j["id"].asString();
	m.round = truncateUtf8(j["round"].asString(), 40);
	m.time = truncateUtf8(j["time"].asString(), 20);
	m.useEventLogos = j["useEventLogos"].asBool(true);
	m.showUpNext = j["showUpNext"].asBool(true);
	m.rules = rulesFromJson(j["rules"], indoorRules());
	m.teams.a = teamFromJson(j["teams"]["A"]);
	m.teams.b = teamFromJson(j["teams"]["B"]);
	const std::string &st = j["status"].asString();
	m.status = st == "draft" ? MatchStatus::Draft
		 : st == "live"  ? MatchStatus::Live
		 : st == "finished" ? MatchStatus::Finished
				    : MatchStatus::Ready;
	if (j["score"].isObject())
		m.score = matchStateFromJson(j["score"], m.rules);
	for (const Json &e : j["log"].asArray())
		m.log.push_back(logEntryFromJson(e, m.id));
	return m;
}

// ---- Event ---------------------------------------------------------------

Json toJson(const Event &e)
{
	Json j = Json::object();
	j.set("formatVersion", e.formatVersion);
	Json ev = Json::object();
	ev.set("title", e.title);
	Json logos = Json::array();
	for (const auto &l : e.logos) {
		Json lj = Json::object();
		lj.set("file", l.file);
		lj.set("side", std::string(1, l.side));
		logos.push(std::move(lj));
	}
	ev.set("logos", std::move(logos));
	if (e.defaultRules)
		ev.set("defaultRules", toJson(*e.defaultRules));
	j.set("event", std::move(ev));
	j.set("settings", toJson(e.settings));
	j.set("currentMatchId", e.currentMatchId);
	Json matches = Json::array();
	for (const auto &m : e.matches)
		matches.push(toJson(m));
	j.set("matches", std::move(matches));
	return j;
}

std::optional<Event> eventFromJson(const Json &j, std::string *error)
{
	auto fail = [&](const char *msg) -> std::optional<Event> {
		if (error)
			*error = msg;
		return std::nullopt;
	};
	if (!j.isObject())
		return fail("not a JSON object");
	const int version = j["formatVersion"].asInt(0);
	if (version != 1)
		return fail("unsupported formatVersion");

	Event e;
	const Json &ev = j["event"];
	e.title = truncateUtf8(ev["title"].asString(), 80);
	for (const Json &l : ev["logos"].asArray()) {
		if (e.logos.size() >= 4)
			break;
		EventLogo logo;
		logo.file = l["file"].asString();
		logo.side = l["side"].asString() == "R" ? 'R' : 'L';
		if (!logo.file.empty())
			e.logos.push_back(std::move(logo));
	}
	if (ev["defaultRules"].isObject())
		e.defaultRules = rulesFromJson(ev["defaultRules"], indoorRules());
	e.settings = settingsFromJson(j["settings"]);

	for (const Json &mj : j["matches"].asArray()) {
		MatchRecord m = matchFromJson(mj);
		if (m.id.empty() || e.findMatch(m.id))
			continue; // ids must be unique and non-empty
		e.matches.push_back(std::move(m));
	}
	if (e.matches.empty())
		return fail("event has no matches");
	e.currentMatchId = j["currentMatchId"].asString();
	if (!e.findMatch(e.currentMatchId))
		e.currentMatchId = e.matches.front().id;
	return e;
}

// ---- Actions -------------------------------------------------------------

std::optional<Action> actionFromJson(const Json &j)
{
	const std::string &name = j["action"].asString();
	TeamId team = TeamId::A;
	const bool hasTeam = parseTeam(j["team"].asString(), team);
	auto needTeam = [&](Action a) -> std::optional<Action> {
		if (!hasTeam)
			return std::nullopt;
		return a;
	};
	if (name == "point") return needTeam(Action::point(team));
	if (name == "removePoint") return needTeam(Action::removePoint(team));
	if (name == "timeout") return needTeam(Action::timeout(team));
	if (name == "cancelTimeout") return needTeam(Action::cancelTimeout(team));
	if (name == "setServe") {
		std::optional<TeamId> left;
		TeamId l = TeamId::A;
		if (parseTeam(j["left"].asString(), l))
			left = l;
		return needTeam(Action::setServe(team, left));
	}
	if (name == "endSet") return Action::endSet();
	if (name == "undo") return Action::undo();
	if (name == "swapSides") return Action::swapSides();
	if (name == "setServer") {
		auto p = playerFromJson(j);
		if (!p)
			return std::nullopt;
		return needTeam(Action::setServer(team, *p));
	}
	// resetMatch is deliberately not remote-controllable: the dock confirms it first.
	return std::nullopt;
}

} // namespace rp
