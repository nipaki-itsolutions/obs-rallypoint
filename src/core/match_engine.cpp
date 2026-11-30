#include "match_engine.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>

namespace rp {

std::string isoUtcNow()
{
	const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
	std::tm tm{};
#ifdef _WIN32
	gmtime_s(&tm, &now);
#else
	gmtime_r(&now, &tm);
#endif
	char buf[32];
	std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
	return buf;
}

namespace {

MatchEngine::Clock defaultClock()
{
	const auto start = std::chrono::steady_clock::now();
	return [start]() {
		LogTime lt;
		lt.t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		lt.wall = isoUtcNow();
		return lt;
	};
}

std::string scoreOf(const Score &s)
{
	return std::to_string(s.a) + "-" + std::to_string(s.b);
}

Result rejected(Reject r)
{
	Result res;
	res.ok = false;
	res.reason = r;
	return res;
}

Result accepted()
{
	Result res;
	res.ok = true;
	return res;
}

void replaceAll(std::string &s, const std::string &from, const std::string &to)
{
	std::size_t pos = 0;
	while ((pos = s.find(from, pos)) != std::string::npos) {
		s.replace(pos, from.size(), to);
		pos += to.size();
	}
}

} // namespace

std::string formatLogText(const std::string &tmpl, const std::string &team, int set, int n, int max)
{
	std::string s = tmpl;
	replaceAll(s, "{team}", team);
	replaceAll(s, "{set}", std::to_string(set));
	replaceAll(s, "{n}", std::to_string(n));
	replaceAll(s, "{max}", std::to_string(max));
	return s;
}

MatchEngine::MatchEngine() : MatchEngine(MatchSetup{MatchInfo{"match", indoorRules(), {"A", "B"}}, initialState()}) {}

MatchEngine::MatchEngine(MatchSetup setup, std::vector<LogEntry> log) : clock_(defaultClock())
{
	reset(std::move(setup), std::move(log));
}

void MatchEngine::reset(MatchSetup setup, std::vector<LogEntry> log)
{
	info_ = std::move(setup.info);
	sanitizeRules(info_.rules);
	state_ = std::move(setup.state);
	initServeOrder();
	state_.status = computeStatus(info_.rules, state_);
	log_ = std::move(log);
	undo_.clear();
}

void MatchEngine::initServeOrder()
{
	for (TeamId t : {TeamId::A, TeamId::B}) {
		auto &order = state_.serveOrder[t];
		if (!order.empty())
			continue;
		for (const Player &p : info_.roster[t]) {
			if (static_cast<int>(order.size()) >= info_.rules.playersOnCourt)
				break;
			if (!p.empty())
				order.push_back(p);
		}
	}
	// Every team with players has a current server (the first one until the operator picks).
	for (TeamId t : {TeamId::A, TeamId::B}) {
		const int n = static_cast<int>(state_.serveOrder[t].size());
		int &i = state_.serverIndex[t];
		if (n == 0)
			i = -1;
		else if (i < 0 || i >= n)
			i = 0;
	}
}

void MatchEngine::updateInfo(const MatchInfo &info)
{
	MatchInfo clean = info;
	sanitizeRules(clean.rules);
	for (auto &snap : undo_)
		if (snap.info.id == clean.id)
			snap.info = clean;
	if (info_.id == clean.id) {
		info_ = clean;
		state_.timeoutsUsed.a = std::min(state_.timeoutsUsed.a, info_.rules.timeouts);
		state_.timeoutsUsed.b = std::min(state_.timeoutsUsed.b, info_.rules.timeouts);
		// Roster removed: the rotation goes with it (no server tag for that team).
		for (TeamId t : {TeamId::A, TeamId::B}) {
			if (info_.roster[t].empty()) {
				state_.serveOrder[t].clear();
				state_.serverIndex[t] = -1;
			}
		}
		initServeOrder();
		state_.status = computeStatus(info_.rules, state_);
	}
}

MatchState MatchEngine::initialState(TeamId firstServe, TeamId leftTeam)
{
	MatchState s;
	s.serve = firstServe;
	s.firstServeOfSet = firstServe;
	s.leftTeam = leftTeam;
	return s;
}

bool MatchEngine::setWonBy(const Rules &r, int set, const Score &p, TeamId &winner)
{
	const int target = r.targetFor(set);
	for (TeamId t : {TeamId::A, TeamId::B}) {
		const int mine = p[t];
		const int theirs = p[other(t)];
		if (mine <= theirs)
			continue;
		if (r.cap && mine >= *r.cap) {
			winner = t;
			return true;
		}
		if (mine >= target && (!r.winBy2 || mine - theirs >= 2)) {
			winner = t;
			return true;
		}
	}
	return false;
}

Status MatchEngine::computeStatus(const Rules &r, const MatchState &s)
{
	Status st;
	if (s.finished) {
		st.kind = StatusKind::MatchWon;
		st.team = s.sets.a > s.sets.b ? TeamId::A : TeamId::B;
		return st;
	}
	if (s.tossNeeded || s.points.a == s.points.b)
		return st;
	const TeamId lead = s.points.a > s.points.b ? TeamId::A : TeamId::B;
	Score next = s.points;
	next[lead] += 1;
	TeamId w = lead;
	if (setWonBy(r, s.set, next, w) && w == lead) {
		st.kind = s.sets[lead] + 1 >= r.setsToWin() ? StatusKind::MatchPoint : StatusKind::SetPoint;
		st.team = lead;
	}
	return st;
}

Result MatchEngine::apply(const Action &a)
{
	switch (a.type) {
	case ActionType::Point: return applyPoint(a.team);
	case ActionType::RemovePoint: return applyRemovePoint(a.team);
	case ActionType::SetServe: return applySetServe(a.team, a.left);
	case ActionType::Timeout: return applyTimeout(a.team);
	case ActionType::CancelTimeout: return applyCancelTimeout(a.team);
	case ActionType::EndSet: return applyEndSet();
	case ActionType::ResetMatch: return applyReset();
	case ActionType::SwapSides: return applySwap();
	case ActionType::LoadMatch: return applyLoad(a);
	case ActionType::Undo: return applyUndo();
	case ActionType::SetServer: return a.player ? applySetServer(a.team, *a.player) : rejected(Reject::BadMatch);
	}
	return rejected(Reject::BadMatch);
}

void MatchEngine::pushSnapshot()
{
	undo_.push_back(Snapshot{info_, state_, log_.size()});
	while (undo_.size() > kUndoDepth)
		undo_.pop_front();
}

void MatchEngine::addLog(LogKind kind, std::string text, std::optional<ActionType> action, std::optional<TeamId> team,
			 std::string score)
{
	LogTime lt = clock_ ? clock_() : LogTime{};
	LogEntry e;
	e.t = lt.t;
	e.wall = std::move(lt.wall);
	e.kind = kind;
	e.text = std::move(text);
	e.score = std::move(score);
	e.matchId = info_.id;
	e.action = action;
	e.team = team;
	log_.push_back(std::move(e));
}

std::string MatchEngine::scoreString() const
{
	return scoreOf(state_.points);
}

void MatchEngine::updateStatus(Result *res)
{
	const Status before = state_.status;
	state_.status = computeStatus(info_.rules, state_);
	if (res && state_.status != before &&
	    (state_.status.kind == StatusKind::SetPoint || state_.status.kind == StatusKind::MatchPoint)) {
		EngineEvent ev{EventName::PointBanner};
		ev.team = state_.status.team;
		ev.set = state_.set;
		ev.banner = state_.status.kind;
		res->events.push_back(ev);
	}
}

void MatchEngine::finishSet(TeamId winner, Result &res)
{
	const Rules &r = info_.rules;
	const int finishedSet = state_.set;
	state_.history.push_back(state_.points);
	state_.sets[winner] += 1;
	state_.switchDue = false;

	EngineEvent setWon{EventName::SetWon};
	setWon.team = winner;
	setWon.set = finishedSet;
	res.events.push_back(setWon);

	if (state_.sets[winner] >= r.setsToWin()) {
		state_.finished = true;
		EngineEvent mw{EventName::MatchWon};
		mw.team = winner;
		mw.set = finishedSet;
		res.events.push_back(mw);
		state_.status = computeStatus(r, state_);
		return;
	}

	const TeamId prevFirst = state_.firstServeOfSet;
	state_.set += 1;
	state_.points = Score{};
	state_.timeoutsUsed = Score{};
	state_.deciderSwitchDone = false;

	if (r.isDecidingSet(state_.set)) {
		// The toss decides serve and sides; the dock asks the operator.
		state_.tossNeeded = true;
	} else {
		state_.firstServeOfSet = other(prevFirst);
		state_.serve = state_.firstServeOfSet;
		if (r.switchAfterEachSet) {
			state_.switchDue = true;
			if (followCourtChanges_)
				state_.leftTeam = other(state_.leftTeam);
			EngineEvent cc{EventName::CourtChange};
			cc.set = state_.set;
			res.events.push_back(cc);
		}
	}
	state_.status = computeStatus(r, state_);
}

Result MatchEngine::applyPoint(TeamId t)
{
	if (state_.finished)
		return rejected(Reject::MatchFinished);
	if (state_.tossNeeded)
		return rejected(Reject::TossNeeded);

	Result res = accepted();
	pushSnapshot();
	const Rules &r = info_.rules;
	const int setBefore = state_.set;

	state_.switchDue = false;
	state_.points[t] += 1;
	state_.serve = t; // the team's server stays as picked (no automatic rotation)

	TeamId w = t;
	if (setWonBy(r, state_.set, state_.points, w)) {
		const std::string final = scoreOf(state_.points);
		finishSet(w, res);
		if (state_.finished)
			addLog(LogKind::Match, formatLogText(texts_.matchWon, name(w), setBefore, 0, 0), ActionType::Point, t,
			       final);
		else
			addLog(LogKind::Set, formatLogText(texts_.setWon, name(w), setBefore, 0, 0), ActionType::Point, t,
			       final);
		return res;
	}

	const bool deciding = r.isDecidingSet(state_.set);
	const int total = state_.points.a + state_.points.b;
	bool courtChange = false;

	if (deciding && r.switchAtInDecider && !state_.deciderSwitchDone && state_.points[t] == *r.switchAtInDecider &&
	    state_.points[other(t)] < *r.switchAtInDecider) {
		courtChange = true;
		state_.deciderSwitchDone = true;
	}
	const std::optional<int> every = deciding ? r.switchEveryDecider : r.switchEvery;
	if (every && *every > 0 && total % *every == 0)
		courtChange = true;

	if (courtChange) {
		state_.switchDue = true;
		if (followCourtChanges_)
			state_.leftTeam = other(state_.leftTeam);
	}

	const bool tto = !deciding && r.technicalTimeoutAt && total == *r.technicalTimeoutAt;
	if (tto) {
		// One combined event: the overlay shows the TTO tag; courtChange tells it sides also change.
		EngineEvent ev{EventName::TechnicalTimeout};
		ev.set = state_.set;
		ev.seconds = r.timeoutSeconds;
		ev.courtChange = courtChange;
		res.events.push_back(ev);
	} else if (courtChange) {
		EngineEvent ev{EventName::CourtChange};
		ev.set = state_.set;
		res.events.push_back(ev);
	}

	updateStatus(&res);

	const std::string &tmpl = tto ? texts_.pointTechnicalTimeout
				      : (courtChange ? texts_.pointCourtChange : texts_.point);
	addLog(LogKind::Point, formatLogText(tmpl, name(t), state_.set, 0, 0), ActionType::Point, t, scoreString());
	return res;
}

Result MatchEngine::applyRemovePoint(TeamId t)
{
	if (state_.finished)
		return rejected(Reject::MatchFinished);
	if (state_.points[t] <= 0)
		return rejected(Reject::BelowZero);

	Result res = accepted();
	pushSnapshot();
	state_.points[t] -= 1;
	state_.switchDue = false;
	updateStatus(nullptr); // corrections never trigger the point banner
	addLog(LogKind::Fix, formatLogText(texts_.removePoint, name(t), state_.set, 0, 0), ActionType::RemovePoint, t,
	       scoreString());
	return res;
}

Result MatchEngine::applySetServe(TeamId t, std::optional<TeamId> left)
{
	if (state_.finished)
		return rejected(Reject::MatchFinished);

	Result res = accepted();
	pushSnapshot();
	const bool wasToss = state_.tossNeeded;
	state_.serve = t;
	// Before the first rally of a set the serve decides who served first in this set.
	if (wasToss || (state_.points.a == 0 && state_.points.b == 0))
		state_.firstServeOfSet = t;
	if (wasToss)
		state_.tossNeeded = false;
	if (left)
		state_.leftTeam = *left;
	updateStatus(nullptr);
	addLog(LogKind::Fix, formatLogText(wasToss ? texts_.toss : texts_.serve, name(t), state_.set, 0, 0),
	       ActionType::SetServe, t, scoreString());
	return res;
}

Result MatchEngine::applyTimeout(TeamId t)
{
	if (state_.finished)
		return rejected(Reject::MatchFinished);
	const int max = info_.rules.timeouts;
	if (state_.timeoutsUsed[t] >= max)
		return rejected(Reject::TimeoutLimit);

	Result res = accepted();
	pushSnapshot();
	state_.timeoutsUsed[t] += 1;
	EngineEvent ev{EventName::TimeoutStarted};
	ev.team = t;
	ev.set = state_.set;
	ev.seconds = info_.rules.timeoutSeconds;
	res.events.push_back(ev);
	addLog(LogKind::Timeout, formatLogText(texts_.timeout, name(t), state_.set, state_.timeoutsUsed[t], max),
	       ActionType::Timeout, t, scoreString());
	return res;
}

// Gives back a timeout taken by mistake (this set only). Unlike Undo it works even when other
// actions happened after the timeout, and it is itself logged and undoable.
Result MatchEngine::applyCancelTimeout(TeamId t)
{
	if (state_.finished)
		return rejected(Reject::MatchFinished);
	if (state_.timeoutsUsed[t] <= 0)
		return rejected(Reject::NoTimeoutToCancel);

	Result res = accepted();
	pushSnapshot();
	state_.timeoutsUsed[t] -= 1;
	EngineEvent ev{EventName::TimeoutCancelled};
	ev.team = t;
	ev.set = state_.set;
	res.events.push_back(ev);
	addLog(LogKind::Fix,
	       formatLogText(texts_.cancelTimeout, name(t), state_.set, state_.timeoutsUsed[t], info_.rules.timeouts),
	       ActionType::CancelTimeout, t, scoreString());
	return res;
}

Result MatchEngine::applyEndSet()
{
	if (state_.finished)
		return rejected(Reject::MatchFinished);
	if (state_.points.a == state_.points.b)
		return rejected(Reject::SetTied);

	Result res = accepted();
	pushSnapshot();
	const int setBefore = state_.set;
	const TeamId w = state_.points.a > state_.points.b ? TeamId::A : TeamId::B;
	const std::string final = scoreString();
	finishSet(w, res);
	if (state_.finished)
		addLog(LogKind::Match, formatLogText(texts_.matchWon, name(w), setBefore, 0, 0), ActionType::EndSet,
		       std::nullopt, final);
	else
		addLog(LogKind::Set, formatLogText(texts_.setEndedManually, name(w), setBefore, 0, 0),
		       ActionType::EndSet, std::nullopt, final);
	return res;
}

Result MatchEngine::applyReset()
{
	Result res = accepted();
	pushSnapshot();
	state_ = initialState();
	initServeOrder();
	updateStatus(nullptr);
	addLog(LogKind::Fix, texts_.reset, ActionType::ResetMatch, std::nullopt, scoreString());
	return res;
}

Result MatchEngine::applySwap()
{
	Result res = accepted();
	pushSnapshot();
	state_.leftTeam = other(state_.leftTeam);
	state_.switchDue = false;
	addLog(LogKind::Fix, texts_.swapSides, ActionType::SwapSides, std::nullopt, scoreString());
	return res;
}

Result MatchEngine::applyLoad(const Action &a)
{
	if (!a.load || a.load->info.id.empty())
		return rejected(Reject::BadMatch);

	Result res = accepted();
	pushSnapshot();
	info_ = a.load->info;
	sanitizeRules(info_.rules);
	state_ = a.load->state;
	initServeOrder();
	updateStatus(nullptr);
	const std::string vs = name(TeamId::A) + " vs " + name(TeamId::B);
	addLog(LogKind::Load, formatLogText(texts_.load, vs, state_.set, 0, 0), ActionType::LoadMatch, std::nullopt,
	       scoreString());
	return res;
}

// Picks who serves for team t: a player already in the order becomes the server; anyone else
// replaces the player at the team's current rotation position (a substitution).
Result MatchEngine::applySetServer(TeamId t, const Player &p)
{
	if (state_.finished)
		return rejected(Reject::MatchFinished);
	if (p.empty())
		return rejected(Reject::BadMatch);

	Result res = accepted();
	pushSnapshot();
	auto &order = state_.serveOrder[t];
	int &idx = state_.serverIndex[t];
	int found = -1;
	for (int i = 0; i < static_cast<int>(order.size()); ++i)
		if (order[static_cast<std::size_t>(i)] == p)
			found = i;
	if (found >= 0) {
		idx = found;
	} else if (idx >= 0 && idx < static_cast<int>(order.size())) {
		order[static_cast<std::size_t>(idx)] = p;
	} else if (static_cast<int>(order.size()) < info_.rules.playersOnCourt) {
		order.push_back(p);
		idx = static_cast<int>(order.size()) - 1;
	} else {
		order[0] = p;
		idx = 0;
	}
	std::string text = formatLogText(texts_.server, name(t), state_.set, 0, 0);
	const std::string tag = "{player}";
	if (const auto pos = text.find(tag); pos != std::string::npos)
		text.replace(pos, tag.size(), p.label());
	addLog(LogKind::Fix, text, ActionType::SetServer, t, scoreString());
	return res;
}

Result MatchEngine::applyUndo()
{
	if (undo_.empty())
		return rejected(Reject::NothingToUndo);

	Snapshot snap = std::move(undo_.back());
	undo_.pop_back();
	info_ = std::move(snap.info);
	state_ = std::move(snap.state);
	if (snap.logIndex < log_.size())
		log_[snap.logIndex].undone = true;
	addLog(LogKind::Undo, texts_.undo, ActionType::Undo, std::nullopt, scoreString());
	return accepted();
}

} // namespace rp
