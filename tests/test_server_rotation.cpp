// Server per team (optional rosters). No automatic rotation: points never change the server;
// the operator picks it (SetServer). Also: roster parsing, persistence.
#include "model/serialize.hpp"
#include "test_helpers.hpp"

using namespace rp;

namespace {

std::vector<Player> roster(int first, int count)
{
	std::vector<Player> r;
	for (int i = 0; i < count; ++i)
		r.push_back(Player{first + i, "P" + std::to_string(first + i)});
	return r;
}

MatchEngine engineWithRosters(const Rules &rules, int sizeA = 8, int sizeB = 8)
{
	MatchInfo info{"m1", rules, {"ALPHA", "BRAVO"}};
	info.roster.a = roster(1, sizeA);  // #1..#8
	info.roster.b = roster(11, sizeB); // #11..#18
	MatchEngine e(MatchSetup{info, MatchEngine::initialState()});
	e.setClock(rp::test::fakeClock());
	return e;
}

int serverNo(const MatchEngine &e, TeamId t)
{
	const auto p = e.state().server(t);
	return p ? p->number : -1;
}

} // namespace

TEST_CASE("server: each team with players starts with its first player")
{
	MatchEngine e = engineWithRosters(indoorRules());
	CHECK(e.state().serveOrder.a.size() == 6); // first players-on-court of the roster
	CHECK(serverNo(e, TeamId::A) == 1);
	CHECK(serverNo(e, TeamId::B) == 11);
	MatchEngine beach = engineWithRosters(beachRules(), 3, 2);
	CHECK(beach.state().serveOrder.a.size() == 2);
}

TEST_CASE("server: points and side-outs never change it (no automatic rotation)")
{
	MatchEngine e = engineWithRosters(indoorRules());
	for (int i = 0; i < 5; ++i) {
		REQUIRE(e.apply(Action::point(TeamId::B)).ok); // side-out to B
		REQUIRE(e.apply(Action::point(TeamId::A)).ok); // side-out to A
	}
	CHECK(serverNo(e, TeamId::A) == 1);
	CHECK(serverNo(e, TeamId::B) == 11);
}

TEST_CASE("server: new set, toss and serve corrections don't change it either")
{
	MatchEngine e = engineWithRosters(indoorRules());
	REQUIRE(e.apply(Action::setServer(TeamId::A, Player{4, "P4"})).ok);
	REQUIRE(e.apply(Action::setServer(TeamId::B, Player{13, "P13"})).ok);
	while (e.state().set == 1)
		REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	CHECK(serverNo(e, TeamId::A) == 4);
	CHECK(serverNo(e, TeamId::B) == 13);
	REQUIRE(e.apply(Action::setServe(TeamId::A)).ok);
	CHECK(serverNo(e, TeamId::A) == 4);

	MatchInfo info{"m2", indoorRules(), {"ALPHA", "BRAVO"}};
	info.roster.a = roster(1, 6);
	MatchState s = MatchEngine::initialState();
	s.set = 5;
	s.sets = {2, 2};
	s.tossNeeded = true;
	MatchEngine d(MatchSetup{info, s});
	REQUIRE(d.apply(Action::setServe(TeamId::A)).ok); // toss
	CHECK(serverNo(d, TeamId::A) == 1);
}

TEST_CASE("server: the picker sets it; a bench player substitutes; undo restores")
{
	MatchEngine e = engineWithRosters(indoorRules());
	REQUIRE(e.apply(Action::setServer(TeamId::A, Player{4, "P4"})).ok);
	CHECK(serverNo(e, TeamId::A) == 4);
	REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	CHECK(serverNo(e, TeamId::A) == 4); // still the picked player

	// #8 is on the bench: replaces the player at A's current position (#4).
	REQUIRE(e.apply(Action::setServer(TeamId::A, Player{8, "P8"})).ok);
	CHECK(serverNo(e, TeamId::A) == 8);
	CHECK(e.state().serveOrder.a[3] == (Player{8, "P8"}));
	CHECK(e.log().back().text == "Server ALPHA: #8 P8");
	REQUIRE(e.apply(Action::undo()).ok);
	CHECK(serverNo(e, TeamId::A) == 4);
	CHECK(e.apply(Action::setServer(TeamId::A, Player{})).reason == Reject::BadMatch);
}

TEST_CASE("server is optional: no roster means no server, scoring unchanged")
{
	MatchEngine e = rp::test::makeEngine(indoorRules());
	CHECK_FALSE(e.state().server(TeamId::A).has_value());
	REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	CHECK_FALSE(e.state().server(TeamId::A).has_value());
	CHECK(e.state().points == Score{1, 1});
	MatchEngine half = engineWithRosters(indoorRules(), 6, 0);
	CHECK(serverNo(half, TeamId::A) == 1);
	CHECK_FALSE(half.state().server(TeamId::B).has_value());
}

TEST_CASE("server: adding a roster mid-match gives a server; removing it clears it")
{
	MatchEngine e = rp::test::makeEngine(indoorRules());
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	MatchInfo info = e.info();
	info.roster.a = roster(1, 6);
	e.updateInfo(info);
	CHECK(serverNo(e, TeamId::A) == 1);
	info.roster.a.clear();
	e.updateInfo(info);
	CHECK_FALSE(e.state().server(TeamId::A).has_value());
	CHECK(e.state().serveOrder.a.empty());
}

TEST_CASE("server: an older save with index -1 gets a default server on load")
{
	MatchInfo info{"m1", indoorRules(), {"ALPHA", "BRAVO"}};
	info.roster.a = roster(1, 6);
	MatchState s = MatchEngine::initialState();
	s.serveOrder.a = roster(1, 6);
	s.serverIndex.a = -1;
	MatchEngine e(MatchSetup{info, s});
	CHECK(serverNo(e, TeamId::A) == 1);
}

TEST_CASE("players: number and name are each optional")
{
	CHECK((Player{7, "SANTOS"}).label() == "#7 SANTOS");
	CHECK((Player{7, ""}).label() == "#7");
	CHECK((Player{-1, "SANTOS"}).label() == "SANTOS");
	CHECK((Player{}).empty());
	CHECK(playerFromJson(*Json::parse(R"({"number":7})"))->label() == "#7");
	CHECK(playerFromJson(*Json::parse(R"({"name":"LI"})"))->label() == "LI");
	CHECK_FALSE(playerFromJson(*Json::parse(R"({"number":120})"))); // out of range and no name
	auto a = actionFromJson(*Json::parse(R"({"action":"setServer","team":"B","number":9})"));
	REQUIRE(a);
	CHECK(a->type == ActionType::SetServer);
	CHECK(a->player->number == 9);
	CHECK_FALSE(actionFromJson(*Json::parse(R"({"action":"setServer","team":"B"})")));
}

TEST_CASE("rosters and the picked server survive save / load")
{
	MatchRecord m;
	m.id = "m1";
	m.teams.a.name = "ALPHA";
	m.teams.a.players = {Player{7, "SANTOS"}, Player{-1, "CRUZ"}, Player{12, ""}};
	MatchEngine e(m.setup());
	REQUIRE(e.apply(Action::setServer(TeamId::A, Player{-1, "CRUZ"})).ok);
	REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	m.score = e.state();

	const MatchRecord back = matchFromJson(toJson(m));
	REQUIRE(back.teams.a.players.size() == 3);
	CHECK(back.teams.a.players[1].label() == "CRUZ");
	CHECK(back.teams.a.players[2].label() == "#12");
	REQUIRE(back.score);
	CHECK(back.score->server(TeamId::A)->label() == "CRUZ");
	CHECK(toJson(back) == toJson(m));

	auto old = eventFromJson(rp::test::loadJsonFile("examples/sample-event.json"));
	REQUIRE(old);
	CHECK(old->matches[0].teams.a.players.empty());
	CHECK_FALSE(old->matches[0].score->server(TeamId::A).has_value());
}

TEST_CASE("roster text: one player per line, number and name optional")
{
	const auto ps = parseRoster("7 Santos\n#12\n  Cruz  \n\n3  Dela Cruz\n123abc\n");
	REQUIRE(ps.size() == 5);
	CHECK(ps[0] == (Player{7, "Santos"}));
	CHECK(ps[1] == (Player{12, ""}));
	CHECK(ps[2] == (Player{-1, "Cruz"}));
	CHECK(ps[3] == (Player{3, "Dela Cruz"}));
	CHECK(ps[4] == (Player{-1, "123abc"})); // not a number + name: kept as a name
	CHECK(parseRoster(formatRoster(ps)) == ps); // round trip
	CHECK(parseRoster("").empty());
	CHECK(parseRoster("   \n\n").empty());
}
