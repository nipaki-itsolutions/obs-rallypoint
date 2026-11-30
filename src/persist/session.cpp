#include "session.hpp"

#include "../model/serialize.hpp"
#include "file_io.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <set>
#include <system_error>
#include <unordered_map>

namespace fs = std::filesystem;

namespace rp {

namespace {

// Log time when OBS isn't streaming/recording: seconds since the session opened,
// continuing from the last logged time so a restart never makes the log go backwards.
MatchEngine::Clock continuingClock(double base)
{
	const auto start = std::chrono::steady_clock::now();
	return [base, start]() {
		LogTime lt;
		lt.t = base + std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		lt.wall = isoUtcNow();
		return lt;
	};
}

bool validQueue(const Event &e)
{
	if (e.matches.empty())
		return false;
	std::set<std::string> ids;
	for (const auto &m : e.matches)
		if (m.id.empty() || !ids.insert(m.id).second)
			return false;
	return ids.count(e.currentMatchId) == 1;
}

} // namespace

std::unique_ptr<Session> Session::open(const fs::path &eventFile, std::string *error, Autosaver::ErrorFn onSaveError)
{
	std::error_code ec;
	if (!fs::exists(eventFile, ec)) {
		fs::create_directories(eventFile.parent_path(), ec);
		auto s = std::make_unique<Session>(makeDefaultEvent(), eventFile, std::move(onSaveError));
		s->save();
		return s;
	}
	const auto text = readFile(eventFile, error);
	if (!text)
		return nullptr;
	std::string parseError;
	const auto json = Json::parse(*text, &parseError);
	if (!json) {
		if (error)
			*error = "event file is not valid JSON: " + parseError;
		return nullptr;
	}
	auto event = eventFromJson(*json, error);
	if (!event)
		return nullptr;
	auto s = std::make_unique<Session>(std::move(*event), eventFile, std::move(onSaveError));
	s->resumeAvailable_ = s->event_.resumableMatch() != nullptr;
	return s;
}

Session::Session(Event event, fs::path eventFile, Autosaver::ErrorFn onSaveError)
	: event_(std::move(event)), file_(std::move(eventFile)), saver_(file_, std::move(onSaveError))
{
	if (!validQueue(event_)) {
		if (event_.matches.empty())
			event_ = makeDefaultEvent();
		if (!event_.findMatch(event_.currentMatchId))
			event_.currentMatchId = event_.matches.front().id;
	}
	rebuildEngine();
}

void Session::rebuildEngine()
{
	std::vector<LogEntry> log;
	double lastT = 0;
	for (const auto &m : event_.matches) {
		for (LogEntry e : m.log) {
			e.matchId = m.id;
			lastT = std::max(lastT, e.t);
			log.push_back(std::move(e));
		}
	}
	const MatchRecord *cur = event_.findMatch(event_.currentMatchId);
	engine_.reset(cur->setup(), std::move(log));
	engine_.setFollowCourtChanges(event_.settings.followCourtChanges);
	engine_.setClock(continuingClock(lastT));
}

const MatchRecord &Session::currentMatch() const
{
	return *event_.findMatch(event_.currentMatchId);
}

Result Session::apply(Action action)
{
	if (action.type == ActionType::LoadMatch && !action.load) {
		const MatchRecord *rec = event_.findMatch(action.matchId);
		if (!rec || rec->id == engine_.info().id) {
			Result r;
			r.reason = Reject::BadMatch;
			return r;
		}
		action.load = rec->setup();
	}
	Result r = engine_.apply(action);
	if (r.ok) {
		resumeAvailable_ = false;
		syncFromEngine();
		save();
	}
	return r;
}

Result Session::loadMatch(const std::string &id)
{
	Action a;
	a.type = ActionType::LoadMatch;
	a.matchId = id;
	return apply(std::move(a));
}

Result Session::loadNextMatch()
{
	const MatchRecord *next = event_.nextMatch();
	if (!next) {
		Result r;
		r.reason = Reject::BadMatch;
		return r;
	}
	return loadMatch(next->id);
}

bool Session::editEvent(const std::function<void(Event &)> &edit)
{
	Event copy = event_;
	edit(copy);
	// The engine owns the current match id, its score and every log.
	copy.currentMatchId = engine_.info().id;
	if (!validQueue(copy))
		return false;
	for (auto &m : copy.matches)
		sanitizeRules(m.rules);
	event_ = std::move(copy);
	for (const auto &m : event_.matches)
		engine_.updateInfo(m.setup().info);
	engine_.setFollowCourtChanges(event_.settings.followCourtChanges);
	syncFromEngine();
	save();
	return true;
}

void Session::syncFromEngine()
{
	const std::string &cur = engine_.info().id;
	event_.currentMatchId = cur;

	std::unordered_map<std::string, MatchRecord *> byId;
	for (auto &m : event_.matches) {
		m.log.clear();
		byId[m.id] = &m;
	}
	for (const auto &e : engine_.log()) {
		auto it = byId.find(e.matchId);
		if (it != byId.end())
			it->second->log.push_back(e);
	}
	for (auto &m : event_.matches) {
		if (m.id == cur) {
			m.score = engine_.state();
			m.status = m.score->finished ? MatchStatus::Finished : MatchStatus::Live;
		} else if (m.score && m.score->finished) {
			m.status = MatchStatus::Finished;
		} else if (m.status == MatchStatus::Live && !(m.score && m.score->started())) {
			m.status = MatchStatus::Ready; // e.g. "Load next match" was undone
		} else if (m.status == MatchStatus::Finished && m.score && !m.score->finished) {
			m.status = MatchStatus::Live; // the winning point was undone after leaving the match
		}
	}
}

std::string Session::serialize() const
{
	return toJson(event_).dump(2) + "\n";
}

void Session::save()
{
	// Copying the event is ~25x cheaper than serializing it (measured: 0.3 ms vs 8 ms for a
	// day with 1,000+ log entries), so the UI thread only takes the snapshot.
	auto snapshot = std::make_shared<const Event>(event_);
	saver_.submitProducer([snapshot] { return toJson(*snapshot).dump(2) + "\n"; });
}

} // namespace rp
