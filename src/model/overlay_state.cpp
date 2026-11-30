#include "overlay_state.hpp"

#include "serialize.hpp"

namespace rp {

std::string assetUrl(const std::string &relative)
{
	if (relative.empty())
		return {};
	std::string r = relative;
	for (char &c : r)
		if (c == '\\')
			c = '/';
	if (r.rfind("assets/", 0) == 0)
		r.erase(0, 7);
	return "/assets/" + r;
}

Json visibilityToJson(const Visibility &v)
{
	// ON AIR off hides every graphic; the overlay just reads the flags.
	const bool on = v.onAir;
	Json j = Json::object();
	j.set("onAir", v.onAir);
	j.set("scoreboard", on && v.scoreboard);
	j.set("setScores", on && v.setScores);
	j.set("fullScoreboard", on && v.fullScoreboard);
	j.set("autoBanner", on && v.autoBanner);
	j.set("timeoutTag", on && v.timeoutTag);
	j.set("eventLogos", on && v.eventLogos);
	j.set("rotateLogos", on && v.rotateLogos);
	j.set("logoCard", on && v.logoCard);
	j.set("serverTag", on && v.serverTag);
	j.set("serverTagSeconds", v.serverTagSeconds);
	j.set("logoScale", v.logoScale);
	j.set("serverTagShowId", v.serverTagShowId);
	j.set("serverTagHideId", v.serverTagHideId);
	j.set("serverTagHeld", v.serverTagHeld);
	return j;
}

namespace {

Json teamJson(const Team &t, const std::string &fallbackName)
{
	Json j = Json::object();
	j.set("name", t.name.empty() ? fallbackName : t.name);
	j.set("short", t.shortName);
	j.set("subtitle", t.subtitle);
	Json colors = Json::array();
	colors.push(t.colors[0]);
	colors.push(t.colors[1]);
	j.set("colors", std::move(colors));
	Json logos = Json::array();
	for (const auto &l : t.logos)
		logos.push(assetUrl(l));
	j.set("logos", std::move(logos));
	return j;
}

std::string vsLabel(const MatchRecord &m)
{
	const std::string a = m.teams.a.name.empty() ? "A" : m.teams.a.name;
	const std::string b = m.teams.b.name.empty() ? "B" : m.teams.b.name;
	return a + " vs " + b;
}

} // namespace

Json overlayState(const Event &event, const MatchEngine &engine, const Visibility &vis)
{
	const MatchInfo &info = engine.info();
	const MatchState &s = engine.state();
	const MatchRecord *rec = event.findMatch(info.id);

	Json ev = Json::object();
	ev.set("title", event.title);
	Json logos = Json::array();
	const bool useEventLogos = !rec || rec->useEventLogos;
	if (useEventLogos) {
		for (const auto &l : event.logos) {
			Json lj = Json::object();
			lj.set("src", assetUrl(l.file));
			lj.set("side", std::string(1, l.side));
			logos.push(std::move(lj));
		}
	}
	ev.set("logos", std::move(logos));

	const Settings &st = event.settings;
	Json settings = Json::object();
	settings.set("theme", st.theme);
	settings.set("view", st.view);
	settings.set("scale", st.scale);
	settings.set("logoLayout", st.logoLayout);
	settings.set("logoPlacement", st.logoPlacement);
	settings.set("corner", st.corner);
	settings.set("rotateSeconds", st.rotateSeconds);
	settings.set("animation", st.animation);
	settings.set("safeArea", st.safeArea);
	settings.set("reduceMotion", st.animation == "none");

	Json m = Json::object();
	m.set("id", info.id);
	m.set("round", rec ? rec->round : std::string());
	Json rules = Json::object();
	rules.set("bestOf", info.rules.bestOf);
	rules.set("points", info.rules.points);
	rules.set("decider", info.rules.decider);
	rules.set("winBy", info.rules.winBy2 ? 2 : 1);
	rules.set("cap", info.rules.cap ? Json(*info.rules.cap) : Json(nullptr));
	rules.set("timeouts", info.rules.timeouts);
	rules.set("timeoutSeconds", info.rules.timeoutSeconds);
	m.set("rules", std::move(rules));
	Json teams = Json::object();
	teams.set("A", teamJson(rec ? rec->teams.a : Team{}, info.names.a));
	teams.set("B", teamJson(rec ? rec->teams.b : Team{}, info.names.b));
	m.set("teams", std::move(teams));
	m.set("leftTeam", str(s.leftTeam));
	m.set("set", s.set);
	m.set("points", toJson(s.points));
	m.set("sets", toJson(s.sets));
	Json hist = Json::array();
	for (const auto &h : s.history)
		hist.push(toJson(h));
	m.set("history", std::move(hist));
	m.set("serve", str(s.serve));
	// Current server of each team (null without a roster); the overlay tags the serving one.
	Json server = Json::object();
	for (TeamId t : {TeamId::A, TeamId::B}) {
		const auto p = s.server(t);
		server.set(str(t), p ? toJson(*p) : Json(nullptr));
	}
	m.set("server", std::move(server));
	m.set("timeoutsUsed", toJson(s.timeoutsUsed));
	Json status = Json::object();
	status.set("kind", str(s.status.kind));
	if (s.status.team)
		status.set("team", str(*s.status.team));
	m.set("status", std::move(status));
	m.set("firstServeOfSet", str(s.firstServeOfSet));
	m.set("tossNeeded", s.tossNeeded);
	m.set("switchDue", s.switchDue);
	m.set("finished", s.finished);

	Json state = Json::object();
	state.set("event", std::move(ev));
	state.set("settings", std::move(settings));
	state.set("visibility", visibilityToJson(vis));
	state.set("match", std::move(m));
	const MatchRecord *next = event.nextMatch();
	if (next && next->id != info.id && (!rec || rec->showUpNext)) {
		Json nj = Json::object();
		nj.set("id", next->id);
		nj.set("label", vsLabel(*next));
		nj.set("round", next->round);
		state.set("next", std::move(nj));
	} else {
		state.set("next", nullptr);
	}
	return state;
}

Json stateMessage(const Json &state, std::uint64_t rev)
{
	Json j = Json::object();
	j.set("type", "state");
	j.set("rev", static_cast<double>(rev));
	j.set("state", state);
	return j;
}

Json eventMessage(const EngineEvent &ev, const MatchInfo &info)
{
	Json data = Json::object();
	if (ev.team) {
		data.set("team", str(*ev.team));
		data.set("name", info.names[*ev.team]);
	}
	if (ev.set > 0)
		data.set("set", ev.set);
	if (ev.seconds > 0)
		data.set("seconds", ev.seconds);
	if (ev.name == EventName::PointBanner)
		data.set("kind", str(ev.banner));
	if (ev.name == EventName::TechnicalTimeout)
		data.set("courtChange", ev.courtChange);
	Json j = Json::object();
	j.set("type", "event");
	j.set("name", str(ev.name));
	j.set("data", std::move(data));
	return j;
}

} // namespace rp
