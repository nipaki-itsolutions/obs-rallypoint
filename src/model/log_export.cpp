#include "log_export.hpp"

#include <cmath>
#include <cstdio>

namespace rp {

std::string formatClock(double seconds, bool alwaysHours)
{
	const long long total = seconds > 0 ? static_cast<long long>(std::floor(seconds)) : 0;
	const long long h = total / 3600, m = (total / 60) % 60, s = total % 60;
	char buf[32];
	if (h > 0 || alwaysHours)
		std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", h, m, s);
	else
		std::snprintf(buf, sizeof buf, "%lld:%02lld", m, s);
	return buf;
}

namespace {

std::string csvField(const std::string &v)
{
	bool quote = false;
	for (const char c : v)
		if (c == ',' || c == '"' || c == '\n' || c == '\r')
			quote = true;
	// Guard against spreadsheet formula injection from team names.
	const bool formula = !v.empty() && (v[0] == '=' || v[0] == '+' || v[0] == '-' || v[0] == '@');
	std::string body = formula ? "'" + v : v;
	if (!quote && !formula)
		return body;
	std::string out = "\"";
	for (const char c : body) {
		if (c == '"')
			out += '"';
		out += c;
	}
	out += '"';
	return out;
}

} // namespace

std::string logToCsv(const std::vector<LogEntry> &log)
{
	std::string out = "time,seconds,wall,kind,text,score,undone\r\n";
	for (const auto &e : log) {
		char secs[32];
		std::snprintf(secs, sizeof secs, "%.3f", e.t);
		out += formatClock(e.t, true) + "," + secs + "," + csvField(e.wall) + "," + str(e.kind) + "," +
		       csvField(e.text) + "," + csvField(e.score) + "," + (e.undone ? "yes" : "no") + "\r\n";
	}
	return out;
}

std::string videoChapters(const std::vector<LogEntry> &log, const std::string &startLabel)
{
	std::vector<std::pair<double, std::string>> lines;
	for (const auto &e : log) {
		if (e.undone)
			continue;
		if (e.kind != LogKind::Set && e.kind != LogKind::Match && e.kind != LogKind::Load)
			continue;
		std::string text = e.text;
		if (e.kind != LogKind::Load && !e.score.empty())
			text += " (" + e.score + ")";
		lines.emplace_back(e.t, std::move(text));
	}
	std::string out;
	if (lines.empty() || lines.front().first >= 1.0)
		out += "0:00 " + startLabel + "\n";
	const bool hours = !lines.empty() && lines.back().first >= 3600;
	for (const auto &l : lines)
		out += formatClock(l.first, hours) + " " + l.second + "\n";
	return out;
}

} // namespace rp
