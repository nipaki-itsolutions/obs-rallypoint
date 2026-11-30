#pragma once

#include "core/match_engine.hpp"
#include "model/json.hpp"
#include "persist/file_io.hpp"

#include <doctest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>

namespace rp::test {

inline Json loadJsonFile(const std::string &relative)
{
	std::string err;
	const auto text = readFile(std::filesystem::u8path(std::string(RP_SOURCE_DIR) + "/" + relative), &err);
	REQUIRE_MESSAGE(text.has_value(), err);
	auto j = Json::parse(*text, &err);
	REQUIRE_MESSAGE(j.has_value(), err);
	return *j;
}

// Deterministic clock: each log entry is one second after the previous one.
inline MatchEngine::Clock fakeClock()
{
	auto t = std::make_shared<double>(0.0);
	return [t]() {
		*t += 1.0;
		return LogTime{*t, "2026-11-28T00:00:00Z"};
	};
}

inline MatchEngine makeEngine(const Rules &rules, MatchState start = MatchEngine::initialState())
{
	MatchEngine e(MatchSetup{MatchInfo{"m1", rules, {"ALPHA", "BRAVO"}}, start});
	e.setClock(fakeClock());
	return e;
}

// A fresh, empty directory under the system temp folder; removed on destruction.
class TempDir {
public:
	TempDir()
	{
		static std::atomic<int> counter{0};
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		path_ = std::filesystem::temp_directory_path() /
			("rallypoint-test-" + std::to_string(stamp) + "-" + std::to_string(counter++));
		std::filesystem::create_directories(path_);
	}
	~TempDir()
	{
		std::error_code ec;
		std::filesystem::remove_all(path_, ec);
	}
	TempDir(const TempDir &) = delete;
	TempDir &operator=(const TempDir &) = delete;
	const std::filesystem::path &path() const { return path_; }

private:
	std::filesystem::path path_;
};

} // namespace rp::test
