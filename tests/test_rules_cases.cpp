// Runs every case in tests/rules-cases.json against MatchEngine.
#include "model/serialize.hpp"
#include "test_helpers.hpp"

#include <set>

using namespace rp;
using rp::test::loadJsonFile;

namespace {

TeamId team(const Json &j)
{
	TeamId t = TeamId::A;
	REQUIRE_MESSAGE(parseTeam(j.asString(), t), "bad team value");
	return t;
}

MatchState startState(const Json &start)
{
	MatchState s = MatchEngine::initialState();
	if (start.contains("set")) s.set = start["set"].asInt();
	if (start.contains("points")) s.points = scoreFromJson(start["points"]);
	if (start.contains("sets")) s.sets = scoreFromJson(start["sets"]);
	if (start.contains("timeoutsUsed")) s.timeoutsUsed = scoreFromJson(start["timeoutsUsed"]);
	if (start.contains("tossNeeded")) s.tossNeeded = start["tossNeeded"].asBool();
	if (start.contains("serve")) s.serve = team(start["serve"]);
	if (start.contains("firstServeOfSet")) s.firstServeOfSet = team(start["firstServeOfSet"]);
	if (start.contains("leftTeam")) s.leftTeam = team(start["leftTeam"]);
	for (const auto &kv : start.asObject()) {
		static const std::set<std::string> known{"set",   "points",          "sets",    "timeoutsUsed",
							 "tossNeeded", "serve", "firstServeOfSet", "leftTeam"};
		CHECK_MESSAGE(known.count(kv.first) == 1, "unknown start key: " << kv.first);
	}
	return s;
}

struct RunResult {
	int rejected = 0;
	std::vector<EngineEvent> lastEvents;
};

RunResult runActions(MatchEngine &e, const Json &actions)
{
	RunResult rr;
	auto run = [&](const Action &a) {
		Result r = e.apply(a);
		if (!r.ok)
			++rr.rejected;
		rr.lastEvents = r.events;
	};
	for (const Json &a : actions.asArray()) {
		REQUIRE(a.size() == 1);
		const auto &kv = a.asObject().front();
		const std::string &key = kv.first;
		const Json &val = kv.second;
		if (key == "point") run(Action::point(team(val)));
		else if (key == "removePoint") run(Action::removePoint(team(val)));
		else if (key == "timeout") run(Action::timeout(team(val)));
		else if (key == "setServe") run(Action::setServe(team(val)));
		else if (key == "undo") run(Action::undo());
		else if (key == "endSet") run(Action::endSet());
		else if (key == "swapSides") run(Action::swapSides());
		else if (key == "resetMatch") run(Action::resetMatch());
		else if (key == "pts") {
			for (const char c : val.asString())
				run(Action::point(c == 'A' ? TeamId::A : TeamId::B));
		} else {
			FAIL("unknown action key: " << key);
		}
	}
	return rr;
}

void checkExpect(const MatchEngine &e, const RunResult &rr, const Json &expect, const MatchState &start, bool following)
{
	const MatchState &s = e.state();
	for (const auto &kv : expect.asObject()) {
		const std::string &key = kv.first;
		const Json &val = kv.second;
		INFO("expect key: " << key);
		if (key == "set") CHECK(s.set == val.asInt());
		else if (key == "points") CHECK(s.points == scoreFromJson(val));
		else if (key == "sets") CHECK(s.sets == scoreFromJson(val));
		else if (key == "timeoutsUsed") CHECK(s.timeoutsUsed == scoreFromJson(val));
		else if (key == "history") {
			REQUIRE(s.history.size() == val.size());
			for (std::size_t i = 0; i < val.size(); ++i)
				CHECK(s.history[i] == scoreFromJson(val.at(i)));
		} else if (key == "status") {
			CHECK(std::string(str(s.status.kind)) == val["kind"].asString());
			if (val.contains("team")) {
				REQUIRE(s.status.team.has_value());
				CHECK(std::string(str(*s.status.team)) == val["team"].asString());
			}
		} else if (key == "finished") CHECK(s.finished == val.asBool());
		else if (key == "switchDue") CHECK(s.switchDue == val.asBool());
		else if (key == "tossNeeded") CHECK(s.tossNeeded == val.asBool());
		else if (key == "serve") CHECK(std::string(str(s.serve)) == val.asString());
		else if (key == "firstServeOfSet") CHECK(std::string(str(s.firstServeOfSet)) == val.asString());
		else if (key == "leftTeam") CHECK(std::string(str(s.leftTeam)) == val.asString());
		else if (key == "leftTeamIfFollowing") {
			if (following)
				CHECK(std::string(str(s.leftTeam)) == val.asString());
			else
				CHECK(s.leftTeam == start.leftTeam);
		} else if (key == "rejected") CHECK(rr.rejected == val.asInt());
		else if (key == "logLength") CHECK(e.log().size() == static_cast<std::size_t>(val.asInt()));
		else if (key == "logUndoneCount") {
			int undone = 0;
			for (const auto &l : e.log())
				undone += l.undone ? 1 : 0;
			CHECK(undone == val.asInt());
		} else if (key == "events") {
			std::vector<std::string> got;
			for (const auto &ev : rr.lastEvents)
				got.push_back(str(ev.name));
			std::vector<std::string> want;
			for (const Json &n : val.asArray())
				want.push_back(n.asString());
			CHECK(got == want);
		} else {
			FAIL("unknown expect key: " << key);
		}
	}
}

} // namespace

TEST_CASE("rules-cases.json: every case passes")
{
	const Json doc = loadJsonFile("tests/rules-cases.json");
	const Json &presets = doc["presets"];
	const auto &cases = doc["cases"].asArray();
	REQUIRE(cases.size() >= 30);

	for (const Json &c : cases) {
		const std::string name = c["name"].asString();
		INFO("case: " << name);
		const Json &rj = c["rules"];
		const Rules rules = rj.isString() ? rulesFromJson(presets[rj.asString()]) : rulesFromJson(rj);
		const MatchState start = startState(c["start"]);

		// Run with "Follow court changes" on (the default) and off.
		for (const bool following : {true, false}) {
			INFO("followCourtChanges: " << following);
			MatchEngine e = rp::test::makeEngine(rules, start);
			e.setFollowCourtChanges(following);
			const RunResult rr = runActions(e, c["actions"]);
			checkExpect(e, rr, c["expect"], start, following);
		}
	}
}

TEST_CASE("rules-cases.json presets match the built-in presets")
{
	const Json doc = loadJsonFile("tests/rules-cases.json");
	auto same = [](Rules a, Rules b) {
		a.preset = b.preset = Preset::Custom;
		// playersOnCourt (serving rotation) was added after rules-cases.json was written.
		a.playersOnCourt = b.playersOnCourt;
		return toJson(a) == toJson(b);
	};
	CHECK(same(rulesFromJson(doc["presets"]["indoor"]), indoorRules()));
	CHECK(same(rulesFromJson(doc["presets"]["beach"]), beachRules()));
}
