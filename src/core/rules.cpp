#include "types.hpp"

#include <algorithm>
#include <iterator>

namespace rp {

Rules indoorRules()
{
	Rules r;
	r.preset = Preset::Indoor;
	r.bestOf = 5;
	r.points = 25;
	r.decider = 15;
	r.winBy2 = true;
	r.cap.reset();
	r.timeouts = 2;
	r.switchEvery.reset();
	r.switchEveryDecider.reset();
	r.switchAtInDecider = 8;
	r.timeoutSeconds = 30;
	r.technicalTimeoutAt.reset();
	r.switchAfterEachSet = true;
	r.playersOnCourt = 6;
	return r;
}

Rules beachRules()
{
	Rules r;
	r.preset = Preset::Beach;
	r.bestOf = 3;
	r.points = 21;
	r.decider = 15;
	r.winBy2 = true;
	r.cap.reset();
	r.timeouts = 1;
	r.switchEvery = 7;
	r.switchEveryDecider = 5;
	r.switchAtInDecider.reset();
	r.timeoutSeconds = 30;
	r.technicalTimeoutAt = 21;
	r.switchAfterEachSet = false;
	r.playersOnCourt = 2;
	return r;
}

namespace {
bool clampInt(int &v, int lo, int hi)
{
	const int c = std::clamp(v, lo, hi);
	const bool changed = c != v;
	v = c;
	return changed;
}
bool clampOpt(std::optional<int> &v, int lo, int hi)
{
	if (!v)
		return false;
	if (*v <= 0) { // 0 or negative means "off"
		v.reset();
		return true;
	}
	return clampInt(*v, lo, hi);
}
} // namespace

bool sanitizeRules(Rules &r)
{
	bool changed = false;
	if (r.bestOf != 1 && r.bestOf != 3 && r.bestOf != 5) {
		r.bestOf = r.bestOf < 2 ? 1 : (r.bestOf < 4 ? 3 : 5);
		changed = true;
	}
	changed |= clampInt(r.points, 1, 99);
	changed |= clampInt(r.decider, 1, 99);
	changed |= clampInt(r.timeouts, 0, 5);
	changed |= clampInt(r.timeoutSeconds, 10, 120);
	changed |= clampInt(r.playersOnCourt, 1, 6);
	changed |= clampOpt(r.cap, 1, 199);
	changed |= clampOpt(r.switchEvery, 1, 99);
	changed |= clampOpt(r.switchEveryDecider, 1, 99);
	changed |= clampOpt(r.switchAtInDecider, 1, 99);
	changed |= clampOpt(r.technicalTimeoutAt, 1, 199);
	return !changed;
}

const char *str(StatusKind k) noexcept
{
	switch (k) {
	case StatusKind::None: return "none";
	case StatusKind::SetPoint: return "setPoint";
	case StatusKind::MatchPoint: return "matchPoint";
	case StatusKind::SetWon: return "setWon";
	case StatusKind::MatchWon: return "matchWon";
	}
	return "none";
}

namespace {
constexpr const char *kActionNames[] = {"point",     "removePoint", "setServe",  "timeout", "endSet",
					"resetMatch", "swapSides",  "loadMatch", "undo",    "setServer",
					"cancelTimeout"};
constexpr const char *kLogKinds[] = {"point", "set", "match", "timeout", "fix", "undo", "load"};
} // namespace

const char *str(ActionType t) noexcept
{
	return kActionNames[static_cast<int>(t)];
}

bool parseActionType(std::string_view s, ActionType &out) noexcept
{
	for (int i = 0; i < static_cast<int>(std::size(kActionNames)); ++i) {
		if (s == kActionNames[i]) {
			out = static_cast<ActionType>(i);
			return true;
		}
	}
	return false;
}

const char *str(LogKind k) noexcept
{
	return kLogKinds[static_cast<int>(k)];
}

bool parseLogKind(std::string_view s, LogKind &out) noexcept
{
	for (int i = 0; i < static_cast<int>(std::size(kLogKinds)); ++i) {
		if (s == kLogKinds[i]) {
			out = static_cast<LogKind>(i);
			return true;
		}
	}
	return false;
}

const char *str(Reject r) noexcept
{
	switch (r) {
	case Reject::None: return "none";
	case Reject::MatchFinished: return "matchFinished";
	case Reject::TossNeeded: return "tossNeeded";
	case Reject::TimeoutLimit: return "timeoutLimit";
	case Reject::BelowZero: return "belowZero";
	case Reject::SetTied: return "setTied";
	case Reject::NothingToUndo: return "nothingToUndo";
	case Reject::BadMatch: return "badMatch";
	case Reject::NoTimeoutToCancel: return "noTimeoutToCancel";
	}
	return "none";
}

const char *str(EventName e) noexcept
{
	switch (e) {
	case EventName::PointBanner: return "pointBanner";
	case EventName::SetWon: return "setWon";
	case EventName::MatchWon: return "matchWon";
	case EventName::TimeoutStarted: return "timeoutStarted";
	case EventName::TechnicalTimeout: return "technicalTimeout";
	case EventName::CourtChange: return "courtChange";
	case EventName::TimeoutCancelled: return "timeoutCancelled";
	}
	return "";
}

} // namespace rp
