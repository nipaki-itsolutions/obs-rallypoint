#include "model/serialize.hpp"
#include "test_helpers.hpp"

using namespace rp;

TEST_CASE("json: parse and dump round-trip")
{
	const char *src = R"({"a":1,"b":[true,false,null],"c":{"d":"x\"y\\z\n"},"e":-2.5,"f":1e3})";
	auto j = Json::parse(src);
	REQUIRE(j);
	CHECK((*j)["a"].asInt() == 1);
	CHECK((*j)["b"].size() == 3);
	CHECK((*j)["b"].at(2).isNull());
	CHECK((*j)["c"]["d"].asString() == "x\"y\\z\n");
	CHECK((*j)["e"].asNumber() == doctest::Approx(-2.5));
	CHECK((*j)["f"].asInt() == 1000);
	auto again = Json::parse(j->dump());
	REQUIRE(again);
	CHECK(*again == *j);
	auto pretty = Json::parse(j->dump(2));
	REQUIRE(pretty);
	CHECK(*pretty == *j);
}

TEST_CASE("json: object keeps insertion order")
{
	Json o = Json::object();
	o.set("z", 1);
	o.set("a", 2);
	o.set("z", 3);
	CHECK(o.dump() == R"({"z":3,"a":2})");
}

TEST_CASE("json: unicode escapes become UTF-8")
{
	auto j = Json::parse(R"(["ñ", "🏐", "Señor"])");
	REQUIRE(j);
	CHECK(j->at(0).asString() == "\xC3\xB1");
	CHECK(j->at(1).asString() == "\xF0\x9F\x8F\x90"); // volleyball emoji
	CHECK(j->at(2).asString() == "Se\xC3\xB1or");
}

TEST_CASE("json: malformed input is rejected with a position")
{
	std::string err;
	CHECK_FALSE(Json::parse("{\"a\":}", &err));
	CHECK(err.find("offset") != std::string::npos);
	CHECK_FALSE(Json::parse("[1,2"));
	CHECK_FALSE(Json::parse("{} x"));
	CHECK_FALSE(Json::parse("\"abc"));
	CHECK_FALSE(Json::parse("01x"));
	CHECK_FALSE(Json::parse(""));
	CHECK_FALSE(Json::parse(std::string(200, '[')));
	CHECK(Json::parse("\xEF\xBB\xBF{}")); // BOM tolerated
}

TEST_CASE("json: lenient accessors never throw")
{
	Json j = Json::parse(R"({"n":"text"})").value();
	CHECK(j["n"].asInt(7) == 7);
	CHECK(j["missing"]["deeper"].asString().empty());
	CHECK(j["n"].at(3).isNull());
	CHECK_FALSE(j["n"].asBool());
}

TEST_CASE("sample-event.json loads and survives a save/load round-trip")
{
	const Json doc = rp::test::loadJsonFile("examples/sample-event.json");
	std::string err;
	auto ev = eventFromJson(doc, &err);
	REQUIRE_MESSAGE(ev, err);
	CHECK(ev->title == "[Event name]");
	CHECK(ev->logos.size() == 4);
	CHECK(ev->logos[2].side == 'R');
	CHECK(ev->matches.size() == 2);
	CHECK(ev->currentMatchId == "m1");
	const MatchRecord &m1 = ev->matches[0];
	CHECK(m1.teams.a.name == "ALPHA");
	CHECK(m1.teams.b.colors[1] == "#ffc72c");
	REQUIRE(m1.score);
	CHECK(m1.score->set == 4);
	CHECK(m1.score->points == Score{24, 22});
	CHECK(m1.score->timeoutsUsed == Score{1, 2});
	CHECK(m1.score->status.kind == StatusKind::MatchPoint); // derived: 2-1 in sets, 24-22
	CHECK(m1.log.size() == 4);
	CHECK(m1.log[2].kind == LogKind::Timeout);
	CHECK_FALSE(ev->matches[1].score.has_value());
	CHECK(ev->settings.hideOnScenes.size() == 1);
	CHECK_FALSE(ev->settings.phoneScoring.enabled);

	auto back = eventFromJson(toJson(*ev));
	REQUIRE(back);
	CHECK(toJson(*back) == toJson(*ev));
}

TEST_CASE("event reader clamps bad values instead of trusting them")
{
	auto j = Json::parse(R"({
	  "formatVersion": 1,
	  "event": {"title": "T"},
	  "settings": {"scale": 9, "theme": "neon", "phoneScoring": {"enabled": true, "pin": "12"}},
	  "currentMatchId": "nope",
	  "matches": [
	    {"id": "x", "rules": {"preset": "beach", "timeouts": 1},
	     "teams": {"A": {"name": "A", "colors": ["red", "#00ff00"]}, "B": {"name": "B", "colors": []}},
	     "status": "live",
	     "score": {"set": 9, "points": {"A": -3, "B": 4}, "timeoutsUsed": {"A": 5, "B": 0}}},
	    {"id": "x", "teams": {}},
	    {"id": "", "teams": {}}
	  ]
	})");
	REQUIRE(j);
	auto ev = eventFromJson(*j);
	REQUIRE(ev);
	CHECK(ev->settings.scale == doctest::Approx(1.5));
	CHECK(ev->settings.theme == "broadcast-dark");
	CHECK_FALSE(ev->settings.phoneScoring.enabled); // never on without a valid PIN
	CHECK(ev->matches.size() == 1);                 // duplicate and empty ids dropped
	CHECK(ev->currentMatchId == "x");
	const MatchRecord &m = ev->matches[0];
	CHECK(m.rules.bestOf == 3);
	CHECK(m.teams.a.colors[0] == "#e0463c"); // invalid colour falls back
	CHECK(m.teams.a.colors[1] == "#00ff00");
	REQUIRE(m.score);
	CHECK(m.score->set == 3);
	CHECK(m.score->points == Score{0, 4});
	CHECK(m.score->timeoutsUsed.a == 1);

	CHECK_FALSE(eventFromJson(*Json::parse(R"({"formatVersion": 2})")));
	CHECK_FALSE(eventFromJson(*Json::parse(R"({"formatVersion": 1, "matches": []})")));
}

TEST_CASE("remote actions parse; reset is not remote-controllable")
{
	auto a = actionFromJson(*Json::parse(R"({"type":"action","action":"point","team":"B"})"));
	REQUIRE(a);
	CHECK(a->type == ActionType::Point);
	CHECK(a->team == TeamId::B);
	CHECK_FALSE(actionFromJson(*Json::parse(R"({"action":"point"})")));
	CHECK_FALSE(actionFromJson(*Json::parse(R"({"action":"resetMatch"})")));
	auto s = actionFromJson(*Json::parse(R"({"action":"setServe","team":"A","left":"B"})"));
	REQUIRE(s);
	CHECK(s->left == TeamId::B);
	CHECK(actionFromJson(*Json::parse(R"({"action":"undo"})")));
}
