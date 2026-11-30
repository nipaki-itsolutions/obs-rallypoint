// Match log export: CSV and a YouTube chapter list. Pure C++.
#pragma once

#include "../core/types.hpp"

#include <string>
#include <vector>

namespace rp {

// "h:mm:ss" (or "m:ss" when shorter than an hour, as YouTube expects).
std::string formatClock(double seconds, bool alwaysHours = false);

// RFC 4180 CSV with a header row: time,seconds,wall,kind,text,score,undone.
std::string logToCsv(const std::vector<LogEntry> &log);

// One line per set/match/load entry that wasn't undone: "12:34 Set 1 won by ALPHA (25-21)".
// YouTube needs the first chapter at 0:00, so one is added if missing.
std::string videoChapters(const std::vector<LogEntry> &log, const std::string &startLabel = "Start");

} // namespace rp
