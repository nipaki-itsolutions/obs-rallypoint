// Scenario tests beyond rules-cases.json: whole matches, deep undo, events, edge cases.
#include "model/serialize.hpp"
#include "test_helpers.hpp"

#include <string>

using namespace rp;
using rp::test::makeEngine;

namespace {

void scoreSet(MatchEngine &e, TeamId winner, int loserPoints)
{
	const int target = e.info().rules.targetFor(e.state().set);
	const TeamId loser = other(winner);
	for (int i = 0; i < loserPoints; ++i)
		REQUIRE(e.apply(Action::point(loser)).ok);
	const int startSet = e.state().set;
	while (e.state().set == startSet && !e.state().finished)
		REQUIRE(e.apply(Action::point(winner)).ok);
	(void)target;
}

bool hasEvent(const Result &r, EventName n)
{
	for (const auto &ev : r.events)
		if (ev.name == n)
			return true;
	return false;
}

} // namespace

TEST_CASE("full 5-set indoor match, then undo every action back to 0-0")
{
	MatchEngine e = makeEngine(indoorRules());
	scoreSet(e, TeamId::A, 21);
	CHECK(e.state().set == 2);
	CHECK(e.state().serve == TeamId::B); // B did not serve first in set 1
	CHECK(e.state().leftTeam == TeamId::B); // courts changed after set 1
	scoreSet(e, TeamId::B, 23);
	scoreSet(e, TeamId::A, 18);
	scoreSet(e, TeamId::B, 20);
	CHECK(e.state().set == 5);
	CHECK(e.state().tossNeeded);
	CHECK(e.apply(Action::point(TeamId::A)).reason == Reject::TossNeeded);

	REQUIRE(e.apply(Action::setServe(TeamId::B, TeamId::A)).ok);
	CHECK_FALSE(e.state().tossNeeded);
	CHECK(e.state().leftTeam == TeamId::A);

	// Deciding set: A leads 8-3 -> teams change courts once.
	for (int i = 0; i < 3; ++i)
		REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	Result r;
	for (int i = 0; i < 8; ++i)
		r = e.apply(Action::point(TeamId::A));
	CHECK(e.state().points == Score{8, 3});
	CHECK(e.state().switchDue);
	CHECK(hasEvent(r, EventName::CourtChange));
	CHECK(e.state().leftTeam == TeamId::B);
	CHECK(e.log().back().text == "Point ALPHA · teams change courts");

	r = e.apply(Action::point(TeamId::A));
	CHECK_FALSE(e.state().switchDue);
	for (int i = 0; i < 6; ++i)
		r = e.apply(Action::point(TeamId::A));
	CHECK(e.state().finished);
	CHECK(e.state().sets == Score{3, 2});
	CHECK(e.state().history.size() == 5);
	CHECK(e.state().history.back() == Score{15, 3});
	CHECK(hasEvent(r, EventName::SetWon));
	CHECK(hasEvent(r, EventName::MatchWon));
	CHECK(e.log().back().kind == LogKind::Match);
	CHECK(e.log().back().text == "Match won by ALPHA");
	CHECK(e.apply(Action::point(TeamId::B)).reason == Reject::MatchFinished);
	CHECK(e.apply(Action::timeout(TeamId::B)).reason == Reject::MatchFinished);

	const std::size_t actions = e.undoDepth();
	CHECK(actions > 100);
	for (std::size_t i = 0; i < actions; ++i)
		REQUIRE(e.apply(Action::undo()).ok);
	CHECK(e.apply(Action::undo()).reason == Reject::NothingToUndo);
	CHECK(e.state().set == 1);
	CHECK(e.state().points == Score{0, 0});
	CHECK(e.state().history.empty());
	CHECK(e.state().leftTeam == TeamId::A);

	// Every action entry is still in the log, marked undone; nothing was deleted.
	std::size_t undone = 0, undoEntries = 0;
	for (const auto &l : e.log()) {
		undone += l.undone ? 1 : 0;
		undoEntries += l.kind == LogKind::Undo ? 1 : 0;
	}
	CHECK(undone == actions);
	CHECK(undoEntries == actions);
	CHECK(e.log().size() == actions * 2);
}

TEST_CASE("full 3-set beach match with switches and technical time-outs")
{
	MatchEngine e = makeEngine(beachRules());
	int switches = 0, ttos = 0;
	auto pt = [&](TeamId t) {
		Result r = e.apply(Action::point(t));
		REQUIRE(r.ok);
		for (const auto &ev : r.events) {
			switches += ev.name == EventName::CourtChange || (ev.name == EventName::TechnicalTimeout && ev.courtChange);
			ttos += ev.name == EventName::TechnicalTimeout;
		}
	};
	// Set 1: 21-15 (36 points: switches at 7,14,21,28,35; TTO at 21)
	for (int i = 0; i < 15; ++i) { pt(TeamId::A); pt(TeamId::B); }
	for (int i = 0; i < 6; ++i) pt(TeamId::A);
	CHECK(e.state().set == 2);
	CHECK(switches == 5);
	CHECK(ttos == 1);
	CHECK(e.state().leftTeam == TeamId::B); // odd number of switches, following
	// Set 2: B wins 21-19 at the end of a deuce-free run.
	for (int i = 0; i < 19; ++i) { pt(TeamId::A); pt(TeamId::B); }
	pt(TeamId::B);
	pt(TeamId::B);
	CHECK(e.state().set == 3);
	CHECK(e.state().tossNeeded);
	REQUIRE(e.apply(Action::setServe(TeamId::A)).ok);
	// Set 3 to 15, switches every 5, no TTO.
	ttos = 0;
	for (int i = 0; i < 15; ++i) pt(TeamId::A);
	CHECK(ttos == 0);
	CHECK(e.state().finished);
	CHECK(e.state().sets == Score{2, 1});
}

TEST_CASE("technical time-out at 21 that is also a court change says so")
{
	MatchState s = MatchEngine::initialState();
	s.points = {11, 9};
	MatchEngine e = makeEngine(beachRules(), s);
	const Result r = e.apply(Action::point(TeamId::B));
	REQUIRE(r.events.size() == 1);
	CHECK(r.events[0].name == EventName::TechnicalTimeout);
	CHECK(r.events[0].courtChange);
	CHECK(r.events[0].seconds == 30);
	CHECK(e.state().switchDue);
	CHECK(e.log().back().text == "Point BRAVO · technical time-out");
}

TEST_CASE("point banner fires once on reaching set point, not on corrections")
{
	MatchState s = MatchEngine::initialState();
	s.points = {23, 20};
	MatchEngine e = makeEngine(indoorRules(), s);
	Result r = e.apply(Action::point(TeamId::A));
	REQUIRE(r.events.size() == 1);
	CHECK(r.events[0].name == EventName::PointBanner);
	CHECK(r.events[0].banner == StatusKind::SetPoint);
	CHECK(e.apply(Action::point(TeamId::B)).events.empty()); // 24-21: still set point, no new banner
	CHECK(e.state().status.kind == StatusKind::SetPoint);
	REQUIRE(e.apply(Action::removePoint(TeamId::A)).ok);     // 23-21: no longer set point
	CHECK(e.state().status.kind == StatusKind::None);
	r = e.apply(Action::undo());                              // back to 24-21: no banner on undo
	CHECK(r.events.empty());
	CHECK(e.state().status.kind == StatusKind::SetPoint);
}

TEST_CASE("timeouts: event carries the countdown; log counts n of max")
{
	MatchEngine e = makeEngine(indoorRules());
	Result r = e.apply(Action::timeout(TeamId::B));
	REQUIRE(r.events.size() == 1);
	CHECK(r.events[0].name == EventName::TimeoutStarted);
	CHECK(r.events[0].team == TeamId::B);
	CHECK(r.events[0].seconds == 30);
	CHECK(e.log().back().text == "Timeout BRAVO (1 of 2)");
	CHECK(e.log().back().kind == LogKind::Timeout);
	CHECK(e.apply(Action::timeout(TeamId::B)).ok);
	CHECK(e.apply(Action::timeout(TeamId::B)).reason == Reject::TimeoutLimit);
}

TEST_CASE("cancel timeout gives one back without undoing later points; it is undoable")
{
	MatchEngine e = makeEngine(indoorRules());
	REQUIRE(e.apply(Action::point(TeamId::A)).ok); // serve: A
	CHECK(e.apply(Action::cancelTimeout(TeamId::B)).reason == Reject::NoTimeoutToCancel);

	REQUIRE(e.apply(Action::timeout(TeamId::B)).ok);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok); // something after the timeout
	REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	const Result r = e.apply(Action::cancelTimeout(TeamId::B));
	REQUIRE(r.ok);
	REQUIRE(r.events.size() == 1);
	CHECK(r.events[0].name == EventName::TimeoutCancelled);
	CHECK(r.events[0].team == TeamId::B);
	CHECK(e.state().timeoutsUsed.b == 0);
	CHECK(e.state().points.a == 2); // the points scored after the timeout are kept
	CHECK(e.state().points.b == 1);
	CHECK(e.state().serve == TeamId::B);
	CHECK(e.log().back().text == "Timeout cancelled: BRAVO (0 of 2 used)");
	CHECK(e.log().back().action == ActionType::CancelTimeout);
	CHECK(e.apply(Action::cancelTimeout(TeamId::B)).reason == Reject::NoTimeoutToCancel);
	CHECK(e.apply(Action::cancelTimeout(TeamId::A)).reason == Reject::NoTimeoutToCancel);

	// Undo brings the cancelled timeout back, exactly.
	REQUIRE(e.apply(Action::undo()).ok);
	CHECK(e.state().timeoutsUsed.b == 1);
	CHECK(e.state().points.a == 2);
	// After two timeouts the team can still take one again once one is cancelled.
	REQUIRE(e.apply(Action::timeout(TeamId::B)).ok);
	CHECK(e.apply(Action::timeout(TeamId::B)).reason == Reject::TimeoutLimit);
	REQUIRE(e.apply(Action::cancelTimeout(TeamId::B)).ok);
	CHECK(e.apply(Action::timeout(TeamId::B)).ok);
}

TEST_CASE("cancel timeout is a remote action and survives a save / load")
{
	Json msg = Json::object();
	msg.set("type", "action");
	msg.set("action", "cancelTimeout");
	msg.set("team", "A");
	const auto a = actionFromJson(msg);
	REQUIRE(a);
	CHECK(a->type == ActionType::CancelTimeout);
	CHECK(a->team == TeamId::A);
	ActionType parsed = ActionType::Point;
	REQUIRE(parseActionType(str(ActionType::CancelTimeout), parsed));
	CHECK(parsed == ActionType::CancelTimeout);
	CHECK(std::string(str(Reject::NoTimeoutToCancel)) == "noTimeoutToCancel");
	CHECK(std::string(str(EventName::TimeoutCancelled)) == "timeoutCancelled");
}

TEST_CASE("manual end set records the current score")
{
	MatchState s = MatchEngine::initialState();
	s.points = {18, 12};
	MatchEngine e = makeEngine(indoorRules(), s);
	REQUIRE(e.apply(Action::endSet()).ok);
	CHECK(e.state().set == 2);
	CHECK(e.state().history.back() == Score{18, 12});
	CHECK(e.log().back().text == "Set 1 ended manually");
	CHECK(e.log().back().score == "18-12");
}

TEST_CASE("undo after the match is won lets scoring continue")
{
	MatchState s = MatchEngine::initialState();
	s.set = 5;
	s.sets = {2, 2};
	s.points = {14, 13};
	MatchEngine e = makeEngine(indoorRules(), s);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	CHECK(e.state().finished);
	REQUIRE(e.apply(Action::undo()).ok);
	CHECK_FALSE(e.state().finished);
	CHECK(e.apply(Action::point(TeamId::B)).ok);
	CHECK(e.state().points == Score{14, 14});
}

TEST_CASE("follow court changes off: switchDue raised but sides stay")
{
	MatchState s = MatchEngine::initialState();
	s.points = {24, 3};
	MatchEngine e = makeEngine(indoorRules(), s);
	e.setFollowCourtChanges(false);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	CHECK(e.state().switchDue);
	CHECK(e.state().leftTeam == TeamId::A);
	REQUIRE(e.apply(Action::swapSides()).ok);
	CHECK(e.state().leftTeam == TeamId::B);
	CHECK_FALSE(e.state().switchDue);
}

TEST_CASE("win by 1 when winBy2 is off; best of 1 plays to the normal target")
{
	Rules r = indoorRules();
	r.winBy2 = false;
	MatchState s = MatchEngine::initialState();
	s.points = {24, 24};
	MatchEngine e = makeEngine(r, s);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	CHECK(e.state().set == 2);

	Rules one = indoorRules();
	one.bestOf = 1;
	CHECK_FALSE(one.isDecidingSet(1));
	CHECK(one.targetFor(1) == 25);
	MatchState s1 = MatchEngine::initialState();
	s1.points = {24, 10};
	MatchEngine e1 = makeEngine(one, s1);
	CHECK(e1.state().status.kind == StatusKind::MatchPoint);
	REQUIRE(e1.apply(Action::point(TeamId::A)).ok);
	CHECK(e1.state().finished);
}

TEST_CASE("serve before the first rally sets firstServeOfSet; mid-set it does not")
{
	MatchEngine e = makeEngine(indoorRules());
	REQUIRE(e.apply(Action::setServe(TeamId::B)).ok);
	CHECK(e.state().firstServeOfSet == TeamId::B);
	REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	REQUIRE(e.apply(Action::setServe(TeamId::A)).ok); // correction
	CHECK(e.state().serve == TeamId::A);
	CHECK(e.state().firstServeOfSet == TeamId::B);
}

TEST_CASE("reset match is logged and undoable")
{
	MatchState s = MatchEngine::initialState();
	s.set = 3;
	s.sets = {1, 1};
	s.points = {7, 9};
	MatchEngine e = makeEngine(indoorRules(), s);
	REQUIRE(e.apply(Action::resetMatch()).ok);
	CHECK(e.state().set == 1);
	CHECK(e.state().points == Score{0, 0});
	REQUIRE(e.apply(Action::undo()).ok);
	CHECK(e.state().set == 3);
	CHECK(e.state().points == Score{7, 9});
}

TEST_CASE("load match switches the engine and undo switches back")
{
	MatchEngine e = makeEngine(indoorRules());
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);

	MatchSetup next{MatchInfo{"m2", beachRules(), {"CHARLIE", "DELTA"}}, MatchEngine::initialState()};
	REQUIRE(e.apply(Action::loadMatch(next)).ok);
	CHECK(e.info().id == "m2");
	CHECK(e.info().rules.bestOf == 3);
	CHECK(e.state().points == Score{0, 0});
	CHECK(e.log().back().kind == LogKind::Load);
	CHECK(e.log().back().matchId == "m2");
	CHECK(e.log().back().text == "Match loaded: CHARLIE vs DELTA");

	REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	REQUIRE(e.apply(Action::undo()).ok);
	REQUIRE(e.apply(Action::undo()).ok);
	CHECK(e.info().id == "m1");
	CHECK(e.state().points == Score{1, 0});
	CHECK(e.log().back().matchId == "m1");

	Action bad;
	bad.type = ActionType::LoadMatch;
	CHECK(e.apply(bad).reason == Reject::BadMatch);
}

TEST_CASE("undo history is capped but at least 100 deep")
{
	MatchEngine e = makeEngine(indoorRules());
	for (int i = 0; i < 700; ++i) {
		REQUIRE(e.apply(Action::point(TeamId::A)).ok);
		REQUIRE(e.apply(Action::removePoint(TeamId::A)).ok);
	}
	CHECK(e.undoDepth() == MatchEngine::kUndoDepth);
	CHECK(MatchEngine::kUndoDepth >= 100);
}

TEST_CASE("updateInfo renames without touching score or undo")
{
	MatchEngine e = makeEngine(indoorRules());
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	MatchInfo info = e.info();
	info.names.a = "ALPHA VC";
	e.updateInfo(info);
	REQUIRE(e.apply(Action::point(TeamId::A)).ok);
	CHECK(e.log().back().text == "Point ALPHA VC");
	REQUIRE(e.apply(Action::undo()).ok);
	CHECK(e.info().names.a == "ALPHA VC"); // undo does not revert the rename
	CHECK(e.state().points == Score{1, 0});
}

TEST_CASE("sanitizeRules clamps impossible values")
{
	Rules r;
	r.bestOf = 4;
	r.points = 0;
	r.timeouts = 9;
	r.cap = 0;
	CHECK_FALSE(sanitizeRules(r));
	CHECK(r.bestOf == 5);
	CHECK(r.points == 1);
	CHECK(r.timeouts == 5);
	CHECK_FALSE(r.cap.has_value());
	Rules ok = indoorRules();
	CHECK(sanitizeRules(ok));
}

TEST_CASE("log text templates are replaceable (locale)")
{
	MatchEngine e = makeEngine(indoorRules());
	LogTexts t;
	t.point = "Puntos {team}";
	e.setLogTexts(t);
	REQUIRE(e.apply(Action::point(TeamId::B)).ok);
	CHECK(e.log().back().text == "Puntos BRAVO");
	CHECK(e.log().back().score == "0-1");
	CHECK(e.log().back().t == doctest::Approx(1.0));
}
