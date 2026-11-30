#include "model/event.hpp"
#include "model/log_export.hpp"
#include "model/qr.hpp"
#include "test_helpers.hpp"

using namespace rp;

namespace {

LogEntry entry(double t, LogKind k, const std::string &text, const std::string &score, bool undone = false)
{
	LogEntry e;
	e.t = t;
	e.kind = k;
	e.text = text;
	e.score = score;
	e.undone = undone;
	return e;
}

} // namespace

TEST_CASE("formatClock")
{
	CHECK(formatClock(0) == "0:00");
	CHECK(formatClock(65.9) == "1:05");
	CHECK(formatClock(3725) == "1:02:05");
	CHECK(formatClock(5, true) == "0:00:05");
	CHECK(formatClock(-3) == "0:00");
}

TEST_CASE("CSV export quotes fields and defuses formulas")
{
	std::vector<LogEntry> log = {entry(5, LogKind::Point, "Point ALPHA, \"the\" best", "1-0"),
				     entry(9, LogKind::Point, "=HYPERLINK(\"x\")", "2-0", true)};
	const std::string csv = logToCsv(log);
	CHECK(csv.rfind("time,seconds,wall,kind,text,score,undone\r\n", 0) == 0);
	CHECK(csv.find("0:00:05,5.000,,point,\"Point ALPHA, \"\"the\"\" best\",1-0,no\r\n") != std::string::npos);
	CHECK(csv.find("\"'=HYPERLINK(\"\"x\"\")\"") != std::string::npos);
	CHECK(csv.find(",yes\r\n") != std::string::npos);
}

TEST_CASE("video chapters list set/match/load entries, skip undone, start at 0:00")
{
	std::vector<LogEntry> log = {
		entry(12, LogKind::Point, "Point A", "1-0"),
		entry(1500, LogKind::Set, "Set 1 won by ALPHA", "25-21"),
		entry(1600, LogKind::Set, "Set 2 won by BRAVO", "20-25", true),
		entry(3000, LogKind::Match, "Match won by ALPHA", "25-19"),
		entry(3100, LogKind::Load, "Match loaded: CHARLIE vs DELTA", "0-0"),
	};
	CHECK(videoChapters(log) == "0:00 Start\n25:00 Set 1 won by ALPHA (25-21)\n50:00 Match won by ALPHA (25-19)\n"
				    "51:40 Match loaded: CHARLIE vs DELTA\n");
	CHECK(videoChapters({}) == "0:00 Start\n");
}

TEST_CASE("mergeQueue keeps scores and logs, recomputes ready/draft, keeps the current match")
{
	Event live = makeDefaultEvent(); // m1 HOME vs AWAY, current
	live.matches[0].status = MatchStatus::Live;
	live.matches[0].score = MatchEngine::initialState();
	live.matches[0].score->points = {5, 3};
	live.matches[0].log.push_back(entry(1, LogKind::Point, "Point HOME", "1-0"));

	std::vector<MatchRecord> edited;
	MatchRecord m2;
	m2.id = newMatchId(live);
	CHECK(m2.id == "m2");
	m2.teams.a.name = "C";
	edited.push_back(m2); // only one name -> draft
	MatchRecord m1 = live.matches[0];
	m1.teams.a.name = "EAGLES";
	m1.score.reset(); // the dialog's copy must not be able to wipe the score
	m1.log.clear();
	edited.push_back(m1);

	mergeQueue(live, edited);
	REQUIRE(live.matches.size() == 2);
	CHECK(live.matches[0].id == "m2");
	CHECK(live.matches[0].status == MatchStatus::Draft);
	CHECK(live.matches[1].teams.a.name == "EAGLES");
	REQUIRE(live.matches[1].score);
	CHECK(live.matches[1].score->points == Score{5, 3});
	CHECK(live.matches[1].log.size() == 1);
	CHECK(live.matches[1].status == MatchStatus::Live);

	// Deleting the current match in the editor doesn't remove it.
	mergeQueue(live, {live.matches[0]});
	REQUIRE(live.matches.size() == 2);
	CHECK(live.findMatch("m1") != nullptr);
}

TEST_CASE("QR code for the phone URL")
{
	const QrMatrix qr = makeQr("http://192.168.1.20:47290/phone");
	REQUIRE(qr.size >= 21);
	CHECK((qr.size - 17) % 4 == 0); // valid QR version size
	CHECK(qr.modules.size() == static_cast<std::size_t>(qr.size * qr.size));
	// Finder patterns: dark outer ring and centre in three corners, light ring inside.
	const std::pair<int, int> corners[] = {{0, 0}, {qr.size - 7, 0}, {0, qr.size - 7}};
	for (const auto &c : corners) {
		CHECK(qr.dark(c.first, c.second));
		CHECK(qr.dark(c.first + 6, c.second + 6));
		CHECK(qr.dark(c.first + 3, c.second + 3));
		CHECK_FALSE(qr.dark(c.first + 1, c.second + 1));
	}
	CHECK_FALSE(qr.dark(-1, 0));
	CHECK(makeQr("http://192.168.1.20:47290/phone").modules == qr.modules); // deterministic
	CHECK(makeQr(std::string(8000, 'x')).size == 0); // too long: empty, no throw
}
