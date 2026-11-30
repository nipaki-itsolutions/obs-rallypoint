#include "event.hpp"

#include "../core/match_engine.hpp"

namespace rp {

const char *str(MatchStatus s) noexcept
{
	switch (s) {
	case MatchStatus::Draft: return "draft";
	case MatchStatus::Ready: return "ready";
	case MatchStatus::Live: return "live";
	case MatchStatus::Finished: return "finished";
	}
	return "ready";
}

MatchSetup MatchRecord::setup() const
{
	MatchSetup s;
	s.info.id = id;
	s.info.rules = rules;
	s.info.names.a = teams.a.name.empty() ? "A" : teams.a.name;
	s.info.names.b = teams.b.name.empty() ? "B" : teams.b.name;
	s.info.roster.a = teams.a.players;
	s.info.roster.b = teams.b.players;
	s.state = score ? *score : MatchEngine::initialState();
	return s;
}

MatchRecord *Event::findMatch(const std::string &id)
{
	for (auto &m : matches)
		if (m.id == id)
			return &m;
	return nullptr;
}

const MatchRecord *Event::findMatch(const std::string &id) const
{
	for (const auto &m : matches)
		if (m.id == id)
			return &m;
	return nullptr;
}

const MatchRecord *Event::nextMatch() const
{
	std::size_t i = 0;
	for (; i < matches.size(); ++i)
		if (matches[i].id == currentMatchId)
			break;
	for (std::size_t j = i + 1; j < matches.size(); ++j)
		if (matches[j].status != MatchStatus::Finished)
			return &matches[j];
	return nullptr;
}

const MatchRecord *Event::resumableMatch() const
{
	auto resumable = [](const MatchRecord &m) {
		return m.status == MatchStatus::Live && m.score && !m.score->finished &&
		       (m.score->started() || !m.log.empty());
	};
	if (const MatchRecord *cur = findMatch(currentMatchId); cur && resumable(*cur))
		return cur;
	for (const auto &m : matches)
		if (resumable(m))
			return &m;
	return nullptr;
}

std::string newMatchId(const Event &e)
{
	for (std::size_t n = e.matches.size() + 1;; ++n) {
		std::string id = "m" + std::to_string(n);
		if (!e.findMatch(id))
			return id;
	}
}

void mergeQueue(Event &live, const std::vector<MatchRecord> &edited)
{
	std::vector<MatchRecord> out;
	out.reserve(edited.size() + 1);
	bool haveCurrent = false;
	for (const MatchRecord &w : edited) {
		if (w.id.empty())
			continue;
		bool dup = false;
		for (const auto &o : out)
			dup |= o.id == w.id;
		if (dup)
			continue;
		MatchRecord m = w;
		if (const MatchRecord *old = live.findMatch(w.id)) {
			m.score = old->score;
			m.log = old->log;
			m.status = old->status;
		} else {
			m.score.reset();
			m.log.clear();
		}
		const bool started = m.score && m.score->started();
		if (m.status != MatchStatus::Live && m.status != MatchStatus::Finished && !started)
			m.status = (!m.teams.a.name.empty() && !m.teams.b.name.empty()) ? MatchStatus::Ready
										 : MatchStatus::Draft;
		haveCurrent |= m.id == live.currentMatchId;
		out.push_back(std::move(m));
	}
	if (!haveCurrent)
		if (const MatchRecord *cur = live.findMatch(live.currentMatchId))
			out.insert(out.begin(), *cur);
	live.matches = std::move(out);
}

std::vector<Player> parseRoster(const std::string &text)
{
	std::vector<Player> out;
	std::size_t start = 0;
	while (start <= text.size() && out.size() < 30) {
		std::size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(start, end - start);
		start = end + 1;
		auto trim = [](std::string s) {
			const auto b = s.find_first_not_of(" \t\r");
			const auto e = s.find_last_not_of(" \t\r");
			return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
		};
		line = trim(line);
		if (line.empty())
			continue;
		Player p;
		std::size_t i = line[0] == '#' ? 1 : 0;
		std::size_t d = i;
		while (d < line.size() && d - i < 3 && line[d] >= '0' && line[d] <= '9')
			++d;
		const bool numberFirst = d > i && (d == line.size() || line[d] == ' ' || line[d] == '\t');
		if (numberFirst && std::stoi(line.substr(i, d - i)) <= 99) {
			p.number = std::stoi(line.substr(i, d - i));
			p.name = trim(line.substr(d));
		} else {
			p.name = line;
		}
		if (p.name.size() > 24)
			p.name.resize(24);
		if (!p.empty())
			out.push_back(std::move(p));
		if (end == text.size())
			break;
	}
	return out;
}

std::string formatRoster(const std::vector<Player> &players)
{
	std::string out;
	for (const Player &p : players) {
		if (p.number >= 0)
			out += std::to_string(p.number);
		if (!p.name.empty())
			out += (p.number >= 0 ? " " : "") + p.name;
		out += "\n";
	}
	return out;
}

Event makeDefaultEvent()
{
	Event e;
	e.title = "Event";
	e.defaultRules = indoorRules();
	MatchRecord m;
	m.id = "m1";
	m.rules = indoorRules();
	m.teams.a.name = "HOME";
	m.teams.a.shortName = "HOM";
	m.teams.a.colors = {"#e0463c", "#ffffff"};
	m.teams.b.name = "AWAY";
	m.teams.b.shortName = "AWY";
	m.teams.b.colors = {"#2f7de1", "#ffc72c"};
	m.status = MatchStatus::Ready;
	e.matches.push_back(m);
	e.currentMatchId = "m1";
	return e;
}

} // namespace rp
