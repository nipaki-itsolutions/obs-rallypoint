#include "model/overlay_state.hpp"
#include "model/serialize.hpp"
#include "test_helpers.hpp"

using namespace rp;

TEST_CASE("overlay state matches the docs/API.md shape")
{
	auto ev = eventFromJson(rp::test::loadJsonFile("examples/sample-event.json"));
	REQUIRE(ev);
	MatchEngine engine(ev->findMatch("m1")->setup());
	Visibility vis;
	const Json st = overlayState(*ev, engine, vis);

	CHECK(st["event"]["title"].asString() == "[Event name]");
	CHECK(st["event"]["logos"].size() == 4);
	CHECK(st["event"]["logos"].at(0)["src"].asString() == "/assets/event-1.png");
	CHECK(st["event"]["logos"].at(3)["side"].asString() == "R");
	CHECK(st["settings"]["theme"].asString() == "broadcast-dark");
	CHECK(st["settings"]["scale"].asNumber() == doctest::Approx(1.0));
	CHECK(st["visibility"]["scoreboard"].asBool());
	CHECK_FALSE(st["visibility"]["fullScoreboard"].asBool());

	const Json &m = st["match"];
	CHECK(m["id"].asString() == "m1");
	CHECK(m["round"].asString() == "Final");
	CHECK(m["rules"]["bestOf"].asInt() == 5);
	CHECK(m["rules"]["winBy"].asInt() == 2);
	CHECK(m["rules"]["cap"].isNull());
	CHECK(m["teams"]["A"]["name"].asString() == "ALPHA");
	CHECK(m["teams"]["A"]["logos"].at(1).asString() == "/assets/alpha-2.png");
	CHECK(m["teams"]["B"]["colors"].at(0).asString() == "#2f7de1");
	CHECK(m["leftTeam"].asString() == "A");
	CHECK(m["set"].asInt() == 4);
	CHECK(m["points"]["A"].asInt() == 24);
	CHECK(m["sets"]["B"].asInt() == 1);
	CHECK(m["history"].size() == 3);
	CHECK(m["history"].at(1)["B"].asInt() == 25);
	CHECK(m["serve"].asString() == "A");
	CHECK(m["timeoutsUsed"]["B"].asInt() == 2);
	CHECK(m["status"]["kind"].asString() == "matchPoint");
	CHECK(m["status"]["team"].asString() == "A");
	CHECK_FALSE(m["tossNeeded"].asBool());
	CHECK_FALSE(m["finished"].asBool());
	CHECK(st["next"]["id"].asString() == "m2");
	CHECK(st["next"]["label"].asString() == "CHARLIE vs DELTA");

	// Small enough to push whole on every change.
	CHECK(stateMessage(st, 128).dump().size() < 4096);
	CHECK(stateMessage(st, 128)["rev"].asInt() == 128);
}

TEST_CASE("ON AIR off hides every graphic; event logos follow the match flag")
{
	auto ev = eventFromJson(rp::test::loadJsonFile("examples/sample-event.json"));
	REQUIRE(ev);
	ev->findMatch("m1")->useEventLogos = false;
	ev->findMatch("m1")->showUpNext = false;
	MatchEngine engine(ev->findMatch("m1")->setup());
	Visibility vis;
	vis.onAir = false;
	const Json st = overlayState(*ev, engine, vis);
	CHECK_FALSE(st["visibility"]["onAir"].asBool());
	CHECK_FALSE(st["visibility"]["scoreboard"].asBool());
	CHECK_FALSE(st["visibility"]["eventLogos"].asBool());
	CHECK(st["event"]["logos"].size() == 0);
	CHECK(st["next"].isNull());
}

TEST_CASE("event messages carry team, set and countdown")
{
	MatchInfo info{"m1", beachRules(), {"ALPHA", "BRAVO"}};
	EngineEvent e{EventName::TimeoutStarted};
	e.team = TeamId::B;
	e.set = 2;
	e.seconds = 30;
	const Json j = eventMessage(e, info);
	CHECK(j["type"].asString() == "event");
	CHECK(j["name"].asString() == "timeoutStarted");
	CHECK(j["data"]["team"].asString() == "B");
	CHECK(j["data"]["name"].asString() == "BRAVO");
	CHECK(j["data"]["seconds"].asInt() == 30);
	CHECK(assetUrl("assets\\x.png") == "/assets/x.png");
	CHECK(assetUrl("") == "");
}

TEST_CASE("server tag visibility and auto-hide seconds reach the overlay")
{
	Visibility v;
	CHECK(visibilityToJson(v)["serverTag"].asBool());
	CHECK(visibilityToJson(v)["serverTagSeconds"].asInt() == 0); // default: stays up
	v.serverTagSeconds = 5;
	CHECK(visibilityToJson(v)["serverTagSeconds"].asInt() == 5);
	v.serverTag = false;
	CHECK_FALSE(visibilityToJson(v)["serverTag"].asBool());
	v.serverTag = true;
	v.onAir = false; // ON AIR off hides it too
	CHECK_FALSE(visibilityToJson(v)["serverTag"].asBool());
}

TEST_CASE("server tag show requests are counted, not triggered by points")
{
	Visibility v;
	CHECK(visibilityToJson(v)["serverTagShowId"].asInt() == 0);
	v.serverTagShowId = 3;
	CHECK(visibilityToJson(v)["serverTagShowId"].asInt() == 3);
	// overlayState never changes the counter itself: scoring can't request a show.
	auto ev = eventFromJson(rp::test::loadJsonFile("examples/sample-event.json"));
	REQUIRE(ev);
	MatchEngine engine(ev->findMatch("m1")->setup());
	REQUIRE(engine.apply(Action::point(TeamId::B)).ok);
	CHECK(overlayState(*ev, engine, v)["visibility"]["serverTagShowId"].asInt() == 3);
}

TEST_CASE("server tag quick hide reaches the overlay")
{
	Visibility v;
	CHECK(visibilityToJson(v)["serverTagHideId"].asInt() == 0);
	CHECK_FALSE(visibilityToJson(v)["serverTagHeld"].asBool());
	v.serverTagHideId = 2;
	v.serverTagHeld = true;
	CHECK(visibilityToJson(v)["serverTagHideId"].asInt() == 2);
	CHECK(visibilityToJson(v)["serverTagHeld"].asBool());
	CHECK(visibilityToJson(v)["serverTag"].asBool()); // quick hide doesn't flip the switch
}
