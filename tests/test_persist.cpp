#include "model/serialize.hpp"
#include "persist/autosaver.hpp"
#include "persist/session.hpp"
#include "test_helpers.hpp"

#include <fstream>

using namespace rp;
using rp::test::TempDir;
namespace fs = std::filesystem;

namespace {

void writeText(const fs::path &p, const std::string &s)
{
	std::ofstream(p, std::ios::binary) << s;
}

std::string sampleEventText()
{
	auto t = readFile(fs::u8path(std::string(RP_SOURCE_DIR) + "/examples/sample-event.json"));
	REQUIRE(t);
	return *t;
}

} // namespace

TEST_CASE("atomic write replaces the file and leaves no temp file")
{
	TempDir dir;
	const fs::path f = dir.path() / "event.json";
	REQUIRE(writeFileAtomic(f, "one"));
	REQUIRE(writeFileAtomic(f, "two"));
	CHECK(readFile(f).value() == "two");
	CHECK_FALSE(fs::exists(dir.path() / "event.json.tmp"));
	std::string err;
	CHECK_FALSE(writeFileAtomic(dir.path() / "missing-dir" / "x.json", "x", &err));
	CHECK_FALSE(err.empty());
}

TEST_CASE("autosaver writes the newest document and flushes on demand")
{
	TempDir dir;
	const fs::path f = dir.path() / "event.json";
	{
		Autosaver saver(f);
		for (int i = 0; i < 50; ++i)
			saver.submit("doc " + std::to_string(i));
		REQUIRE(saver.flush());
		CHECK(readFile(f).value() == "doc 49");
		CHECK(saver.writesCompleted() >= 1);
		CHECK(saver.writesCompleted() <= 50);
		saver.submit("final");
	} // destructor writes what is pending
	CHECK(readFile(f).value() == "final");
}

TEST_CASE("autosaver reports write failures on its thread without crashing")
{
	TempDir dir;
	std::atomic<int> errors{0};
	Autosaver saver(dir.path() / "no-such-dir" / "event.json", [&](const std::string &) { ++errors; });
	saver.submit("x");
	REQUIRE(saver.flush());
	CHECK(errors == 1);
	CHECK(saver.failures() == 1);
}

TEST_CASE("session: a new event file is created with one match")
{
	TempDir dir;
	const fs::path f = dir.path() / "My Event" / "event.json";
	auto s = Session::open(f);
	REQUIRE(s);
	REQUIRE(s->flush());
	CHECK(fs::exists(f));
	CHECK(s->event().matches.size() == 1);
	CHECK_FALSE(s->resumeAvailable());
}

TEST_CASE("session: corrupt event file is refused and left untouched")
{
	TempDir dir;
	const fs::path f = dir.path() / "event.json";
	writeText(f, "{ not json");
	std::string err;
	CHECK_FALSE(Session::open(f, &err));
	CHECK_FALSE(err.empty());
	CHECK(readFile(f).value() == "{ not json");
}

TEST_CASE("crash recovery: reopening restores exact score, serve, timeouts, sets and log")
{
	TempDir dir;
	const fs::path f = dir.path() / "event.json";
	writeText(f, sampleEventText());

	std::string before;
	MatchState stateBefore;
	std::size_t logBefore = 0;
	{
		auto s = Session::open(f);
		REQUIRE(s);
		CHECK(s->resumeAvailable()); // m1 is live at 24-22 in set 4
		CHECK(s->engine().state().points == Score{24, 22});

		REQUIRE(s->apply(Action::point(TeamId::B)).ok);   // 24-23
		REQUIRE(s->apply(Action::timeout(TeamId::A)).ok); // A 2 of 2
		REQUIRE(s->apply(Action::swapSides()).ok);
		REQUIRE(s->apply(Action::point(TeamId::B)).ok);   // 24-24
		REQUIRE(s->apply(Action::point(TeamId::B)).ok);   // 24-25, B set point
		REQUIRE(s->apply(Action::undo()).ok);             // 24-24
		CHECK_FALSE(s->resumeAvailable());
		REQUIRE(s->flush());
		before = s->serialize();
		stateBefore = s->engine().state();
		logBefore = s->engine().log().size();
	} // "OBS is killed": nothing else runs; whatever is on disk is all we have.

	auto s = Session::open(f);
	REQUIRE(s);
	CHECK(s->resumeAvailable());
	const MatchState &st = s->engine().state();
	CHECK(st.set == stateBefore.set);
	CHECK(st.points == Score{24, 24});
	CHECK(st.sets == stateBefore.sets);
	CHECK(st.history.size() == 3);
	CHECK(st.serve == TeamId::B);
	CHECK(st.timeoutsUsed == Score{2, 2});
	CHECK(st.leftTeam == TeamId::B);
	CHECK(s->engine().log().size() == logBefore);
	CHECK(s->engine().log().back().kind == LogKind::Undo);
	CHECK(s->serialize() == before);

	// Log time keeps going forward after a restart.
	const double lastT = s->engine().log().back().t;
	REQUIRE(s->apply(Action::point(TeamId::A)).ok);
	CHECK(s->engine().log().back().t >= lastT);
}

TEST_CASE("session: load next match, undo back, queue statuses follow")
{
	TempDir dir;
	const fs::path f = dir.path() / "event.json";
	writeText(f, sampleEventText());
	auto s = Session::open(f);
	REQUIRE(s);

	REQUIRE(s->loadNextMatch().ok);
	CHECK(s->event().currentMatchId == "m2");
	CHECK(s->engine().info().names.a == "CHARLIE");
	CHECK(s->event().findMatch("m2")->status == MatchStatus::Live);
	CHECK(s->event().findMatch("m1")->status == MatchStatus::Live); // left mid-match, still resumable
	CHECK(s->event().findMatch("m2")->log.size() == 1);
	CHECK(s->event().findMatch("m1")->log.size() == 4);
	CHECK(s->loadNextMatch().reason == Reject::BadMatch); // nothing after m2

	REQUIRE(s->apply(Action::undo()).ok);
	CHECK(s->event().currentMatchId == "m1");
	CHECK(s->engine().state().points == Score{24, 22});
	CHECK(s->event().findMatch("m2")->status == MatchStatus::Ready);
	CHECK(s->event().findMatch("m2")->log.size() == 1); // the load entry, marked undone
	CHECK(s->event().findMatch("m2")->log[0].undone);

	CHECK(s->loadMatch("m1").reason == Reject::BadMatch); // already current
	CHECK(s->loadMatch("zzz").reason == Reject::BadMatch);

	// Finish m1 and check it is marked finished in the queue.
	REQUIRE(s->apply(Action::point(TeamId::A)).ok); // 25-22: set 4 to A, match 3-1
	CHECK(s->engine().state().finished);
	CHECK(s->event().findMatch("m1")->status == MatchStatus::Finished);
	REQUIRE(s->flush());
	auto reopened = Session::open(f);
	REQUIRE(reopened);
	CHECK_FALSE(reopened->resumeAvailable());
	CHECK(reopened->event().findMatch("m1")->status == MatchStatus::Finished);
}

TEST_CASE("session: queue edits apply live and cannot remove the current match")
{
	TempDir dir;
	auto s = Session::open(dir.path() / "event.json");
	REQUIRE(s);
	REQUIRE(s->apply(Action::point(TeamId::A)).ok);

	CHECK(s->editEvent([](Event &e) {
		e.matches[0].teams.a.name = "EAGLES";
		MatchRecord m;
		m.id = "m2";
		m.teams.a.name = "C";
		m.teams.b.name = "D";
		e.matches.push_back(m);
		e.settings.followCourtChanges = false;
	}));
	CHECK(s->engine().info().names.a == "EAGLES");
	CHECK(s->engine().state().points == Score{1, 0}); // score untouched by the edit
	CHECK_FALSE(s->engine().followCourtChanges());
	CHECK(s->event().matches.size() == 2);

	CHECK_FALSE(s->editEvent([](Event &e) { e.matches.erase(e.matches.begin()); }));
	CHECK_FALSE(s->editEvent([](Event &e) { e.matches[1].id = e.matches[0].id; }));
	CHECK(s->event().matches.size() == 2);
}

TEST_CASE("logos are copied into assets/ with relative paths; duplicates reused")
{
	TempDir dir;
	const fs::path eventDir = dir.path() / "event";
	fs::create_directories(eventDir);
	const fs::path src = dir.path() / "Team Alpha Logo.PNG";
	writeText(src, "png-bytes");

	auto rel = copyLogoIntoEvent(eventDir, src, "Alpha VC!");
	REQUIRE(rel);
	CHECK(*rel == "assets/alpha-vc.png");
	CHECK(readFile(eventDir / "assets" / "alpha-vc.png").value() == "png-bytes");

	CHECK(copyLogoIntoEvent(eventDir, src, "Alpha VC!").value() == "assets/alpha-vc.png"); // same bytes
	const fs::path other = dir.path() / "other.png";
	writeText(other, "different");
	CHECK(copyLogoIntoEvent(eventDir, other, "Alpha VC!").value() == "assets/alpha-vc-2.png");
	// Already inside assets/: referenced, not copied again.
	CHECK(copyLogoIntoEvent(eventDir, eventDir / "assets" / "alpha-vc-2.png", "x").value() ==
	      "assets/alpha-vc-2.png");

	const fs::path exe = dir.path() / "evil.exe";
	writeText(exe, "MZ");
	CHECK_FALSE(copyLogoIntoEvent(eventDir, exe, "evil"));
	CHECK_FALSE(copyLogoIntoEvent(eventDir, dir.path() / "missing.png", "m"));
}

TEST_CASE("asset paths cannot escape the assets folder")
{
	TempDir dir;
	fs::create_directories(dir.path() / "assets");
	writeText(dir.path() / "assets" / "a.png", "x");
	writeText(dir.path() / "event.json", "{}");
	CHECK(resolveAssetPath(dir.path(), "assets/a.png"));
	CHECK(resolveAssetPath(dir.path(), "a.png"));
	CHECK_FALSE(resolveAssetPath(dir.path(), "../event.json"));
	CHECK_FALSE(resolveAssetPath(dir.path(), "assets/../event.json"));
	CHECK_FALSE(resolveAssetPath(dir.path(), "assets/sub/../../event.json"));
	CHECK_FALSE(resolveAssetPath(dir.path(), ""));
	CHECK(slugify("  ÁLPHA / Bravo  ") == "lpha-bravo");
	CHECK(slugify("!!!") == "logo");
}
