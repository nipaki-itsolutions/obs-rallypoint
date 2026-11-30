// Event export / import package: round trip, safety checks, backups.
#include "model/serialize.hpp"
#include "persist/event_package.hpp"
#include "persist/file_io.hpp"
#include "test_helpers.hpp"

#include <fstream>

using namespace rp;
using rp::test::TempDir;
namespace fs = std::filesystem;

namespace {

void writeBytes(const fs::path &p, const std::string &s)
{
	fs::create_directories(p.parent_path());
	std::ofstream(p, std::ios::binary) << s;
}

Event eventWithLogos()
{
	Event e = makeDefaultEvent();
	e.title = "City Cup";
	e.matches[0].teams.a.logos = {"assets/home.png"};
	e.matches[0].teams.b.logos = {"assets/away.svg"};
	e.matches[0].teams.a.players = {Player{7, "Santos"}, Player{-1, "Cruz"}};
	e.logos.push_back(EventLogo{"assets/sponsor.jpg", 'R'});
	return e;
}

std::string binaryBytes()
{
	std::string b;
	for (int i = 0; i < 256; ++i)
		b += static_cast<char>(i);
	return b;
}

// A package text with the given asset entry (path, base64 data).
std::string packageWith(const std::string &path, const std::string &data)
{
	Json a = Json::object();
	a.set("path", path);
	a.set("data", data);
	Json list = Json::array();
	list.push(a);
	Json doc = Json::object();
	doc.set("format", kPackageFormat);
	doc.set("version", 1);
	doc.set("event", toJson(makeDefaultEvent()));
	doc.set("assets", list);
	return doc.dump();
}

} // namespace

TEST_CASE("base64 round trips every byte value and every padding length")
{
	const std::string all = binaryBytes();
	for (std::size_t n = 0; n < 10; ++n) {
		const std::string part = all.substr(0, n);
		CHECK(base64Decode(base64Encode(part)).value() == part);
	}
	CHECK(base64Decode(base64Encode(all)).value() == all);
	CHECK(base64Encode("Man") == "TWFu");
	CHECK(base64Encode("Ma") == "TWE=");
	CHECK(base64Encode("M") == "TQ==");
	CHECK_FALSE(base64Decode("TWF"));    // bad length
	CHECK_FALSE(base64Decode("TW!u"));   // bad character
	CHECK_FALSE(base64Decode("T=Fu"));   // padding in the middle
	CHECK_FALSE(base64Decode("TQ==TWFu")); // data after padding
}

TEST_CASE("export then import keeps the event, players, scores and logo bytes")
{
	TempDir src;
	Event e = eventWithLogos();
	e.matches[0].score = MatchState{};
	e.matches[0].score->points = {12, 9};
	writeBytes(src.path() / "assets" / "home.png", binaryBytes());
	writeBytes(src.path() / "assets" / "away.svg", "<svg/>");
	// sponsor.jpg is missing on disk: reported, not fatal.

	std::vector<std::string> missing;
	const auto text = buildEventPackage(e, src.path(), &missing);
	REQUIRE(text);
	REQUIRE(missing.size() == 1);
	CHECK(missing[0] == "assets/sponsor.jpg");

	std::string err;
	const auto pkg = parseEventPackage(*text, &err);
	REQUIRE_MESSAGE(pkg, err);
	CHECK(pkg->event.title == "City Cup");
	CHECK(pkg->event.matches[0].score->points.a == 12);
	CHECK(pkg->event.matches[0].teams.a.players.size() == 2);
	CHECK(pkg->event.matches[0].teams.a.players[0].name == "Santos");
	REQUIRE(pkg->assets.size() == 2);

	TempDir dst;
	REQUIRE(writePackageAssets(*pkg, dst.path(), &err));
	CHECK(readFile(dst.path() / "assets" / "home.png").value() == binaryBytes());
	CHECK(readFile(dst.path() / "assets" / "away.svg").value() == "<svg/>");
}

TEST_CASE("import never turns on phone scoring or a custom theme folder")
{
	Event e = makeDefaultEvent();
	e.settings.phoneScoring.enabled = true;
	e.settings.phoneScoring.pin = "4821";
	e.settings.customThemePath = "C:/somewhere/else";
	TempDir dir;
	const auto text = buildEventPackage(e, dir.path());
	REQUIRE(text);
	const auto pkg = parseEventPackage(*text);
	REQUIRE(pkg);
	CHECK(pkg->phoneScoringWasOn);
	CHECK_FALSE(pkg->event.settings.phoneScoring.enabled);
	CHECK(pkg->event.settings.phoneScoring.pin == "4821");
	CHECK_FALSE(pkg->event.settings.customThemePath.has_value());
}

TEST_CASE("import rejects unsafe logo paths, other formats and newer versions")
{
	const std::string ok = base64Encode("x");
	std::string err;
	CHECK(parseEventPackage(packageWith("assets/logo.png", ok), &err));
	for (const char *bad : {"../evil.png", "assets/../../evil.png", "assets/sub/logo.png", "assets/logo.exe",
				"C:/Windows/logo.png", "/etc/logo.png", "assets/.hidden.png", "assets/a b.png", "assets/"}) {
		CAPTURE(bad);
		CHECK_FALSE(parseEventPackage(packageWith(bad, ok), &err));
	}
	CHECK_FALSE(parseEventPackage(packageWith("assets/logo.png", "@@@@"), &err)); // damaged data

	CHECK_FALSE(parseEventPackage("{\"format\":\"something-else\",\"version\":1}", &err));
	CHECK_FALSE(parseEventPackage("not json at all", &err));
	std::string newer = packageWith("assets/logo.png", ok);
	newer.replace(newer.find("\"version\":1"), 11, "\"version\":99");
	CHECK_FALSE(parseEventPackage(newer, &err));
	CHECK(err.find("newer") != std::string::npos);
}

TEST_CASE("import drops event logo references that point outside assets/")
{
	Event e = makeDefaultEvent();
	e.matches[0].teams.a.logos = {"../../secret.png", "assets/ok.png"};
	e.logos.push_back(EventLogo{"C:/x.png", 'L'});
	Json doc = Json::object();
	doc.set("format", kPackageFormat);
	doc.set("version", 1);
	doc.set("event", toJson(e));
	doc.set("assets", Json::array());
	const auto pkg = parseEventPackage(doc.dump());
	REQUIRE(pkg);
	REQUIRE(pkg->event.matches[0].teams.a.logos.size() == 1);
	CHECK(pkg->event.matches[0].teams.a.logos[0] == "assets/ok.png");
	CHECK(pkg->event.logos.empty());
}

TEST_CASE("backup copies the current event and its logos into backups/<stamp>/")
{
	TempDir dir;
	writeBytes(dir.path() / "assets" / "home.png", "PNG");
	const auto b1 = backupEvent(dir.path(), "{\"current\":true}", "20261130-120000");
	REQUIRE(b1);
	CHECK(readFile(*b1 / "event.json").value() == "{\"current\":true}");
	CHECK(readFile(*b1 / "assets" / "home.png").value() == "PNG");
	// Same stamp twice: a second folder, never an overwrite.
	const auto b2 = backupEvent(dir.path(), "{}", "20261130-120000");
	REQUIRE(b2);
	CHECK(*b1 != *b2);
}
