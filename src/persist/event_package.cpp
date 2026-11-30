#include "event_package.hpp"

#include "../core/match_engine.hpp"
#include "../model/serialize.hpp"
#include "file_io.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <system_error>

namespace fs = std::filesystem;

namespace rp {

namespace {

constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void setError(std::string *error, std::string msg)
{
	if (error)
		*error = std::move(msg);
}

std::string lowerExt(std::string_view path)
{
	const auto dot = path.rfind('.');
	std::string ext = dot == std::string_view::npos ? std::string() : std::string(path.substr(dot));
	std::transform(ext.begin(), ext.end(), ext.begin(),
		       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return ext;
}

// "assets/<name>.<image ext>": one level, safe characters only, no traversal.
bool safeAssetPath(std::string_view p)
{
	if (p.size() < 8 || p.size() > 120 || p.substr(0, 7) != "assets/")
		return false;
	const std::string_view name = p.substr(7);
	if (name.empty() || name.front() == '.')
		return false;
	for (const char c : name) {
		const auto u = static_cast<unsigned char>(c);
		if (!(std::isalnum(u) || c == '-' || c == '_' || c == '.'))
			return false;
	}
	if (name.find("..") != std::string_view::npos)
		return false;
	static const std::array<const char *, 6> kExts{".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"};
	const std::string ext = lowerExt(name);
	return std::any_of(kExts.begin(), kExts.end(), [&](const char *e) { return ext == e; });
}

} // namespace

std::string base64Encode(std::string_view bytes)
{
	std::string out;
	out.reserve((bytes.size() + 2) / 3 * 4);
	std::size_t i = 0;
	for (; i + 2 < bytes.size(); i += 3) {
		const unsigned n = (static_cast<unsigned char>(bytes[i]) << 16) |
				   (static_cast<unsigned char>(bytes[i + 1]) << 8) | static_cast<unsigned char>(bytes[i + 2]);
		out += kB64[(n >> 18) & 63];
		out += kB64[(n >> 12) & 63];
		out += kB64[(n >> 6) & 63];
		out += kB64[n & 63];
	}
	if (i < bytes.size()) {
		unsigned n = static_cast<unsigned char>(bytes[i]) << 16;
		if (i + 1 < bytes.size())
			n |= static_cast<unsigned char>(bytes[i + 1]) << 8;
		out += kB64[(n >> 18) & 63];
		out += kB64[(n >> 12) & 63];
		out += i + 1 < bytes.size() ? kB64[(n >> 6) & 63] : '=';
		out += '=';
	}
	return out;
}

std::optional<std::string> base64Decode(std::string_view text)
{
	if (text.size() % 4 != 0)
		return std::nullopt;
	auto val = [](char c) -> int {
		if (c >= 'A' && c <= 'Z')
			return c - 'A';
		if (c >= 'a' && c <= 'z')
			return c - 'a' + 26;
		if (c >= '0' && c <= '9')
			return c - '0' + 52;
		if (c == '+')
			return 62;
		if (c == '/')
			return 63;
		return -1;
	};
	std::string out;
	out.reserve(text.size() / 4 * 3);
	for (std::size_t i = 0; i < text.size(); i += 4) {
		const bool last = i + 4 == text.size();
		int v[4];
		int pad = 0;
		for (int k = 0; k < 4; ++k) {
			const char c = text[i + static_cast<std::size_t>(k)];
			if (c == '=' && last && k >= 2) {
				v[k] = 0;
				++pad;
				continue;
			}
			if (pad > 0) // data after padding
				return std::nullopt;
			v[k] = val(c);
			if (v[k] < 0)
				return std::nullopt;
		}
		const unsigned n = (static_cast<unsigned>(v[0]) << 18) | (static_cast<unsigned>(v[1]) << 12) |
				   (static_cast<unsigned>(v[2]) << 6) | static_cast<unsigned>(v[3]);
		out += static_cast<char>((n >> 16) & 255);
		if (pad < 2)
			out += static_cast<char>((n >> 8) & 255);
		if (pad < 1)
			out += static_cast<char>(n & 255);
	}
	return out;
}

std::vector<std::string> referencedAssets(const Event &event)
{
	std::vector<std::string> out;
	std::set<std::string> seen;
	auto add = [&](const std::string &p) {
		if (!p.empty() && seen.insert(p).second)
			out.push_back(p);
	};
	for (const auto &l : event.logos)
		add(l.file);
	for (const auto &m : event.matches)
		for (const Team *t : {&m.teams.a, &m.teams.b})
			for (const auto &l : t->logos)
				add(l);
	return out;
}

std::optional<std::string> buildEventPackage(const Event &event, const fs::path &eventDir,
					     std::vector<std::string> *missing, std::string *error)
{
	Json assets = Json::array();
	for (const auto &rel : referencedAssets(event)) {
		const auto abs = resolveAssetPath(eventDir, rel);
		std::error_code ec;
		if (!safeAssetPath(rel) || !abs || !fs::is_regular_file(*abs, ec)) {
			if (missing)
				missing->push_back(rel);
			continue;
		}
		auto bytes = readFile(*abs);
		if (!bytes) {
			if (missing)
				missing->push_back(rel);
			continue;
		}
		Json a = Json::object();
		a.set("path", rel);
		a.set("data", base64Encode(*bytes));
		assets.push(std::move(a));
	}
	Json doc = Json::object();
	doc.set("format", kPackageFormat);
	doc.set("version", kPackageVersion);
	doc.set("exportedAt", isoUtcNow());
	doc.set("event", toJson(event));
	doc.set("assets", std::move(assets));
	std::string text = doc.dump(1);
	if (text.size() > kPackageMaxBytes) {
		setError(error, "the event and its logos are larger than 100 MB");
		return std::nullopt;
	}
	return text;
}

std::optional<EventPackage> parseEventPackage(std::string_view text, std::string *error)
{
	if (text.size() > kPackageMaxBytes) {
		setError(error, "the file is larger than 100 MB");
		return std::nullopt;
	}
	std::string parseError;
	const auto doc = Json::parse(text, &parseError);
	if (!doc || !doc->isObject()) {
		setError(error, "not a Rallypoint event file (" + (parseError.empty() ? "not JSON" : parseError) + ")");
		return std::nullopt;
	}
	if ((*doc)["format"].asString() != kPackageFormat) {
		setError(error, "not a Rallypoint event file");
		return std::nullopt;
	}
	const int version = (*doc)["version"].asInt(0);
	if (version < 1 || version > kPackageVersion) {
		setError(error, "made by a newer version of Rallypoint (format " + std::to_string(version) + ")");
		return std::nullopt;
	}
	std::string eventError;
	auto event = eventFromJson((*doc)["event"], &eventError);
	if (!event) {
		setError(error, "the event inside the file is invalid: " + eventError);
		return std::nullopt;
	}

	EventPackage pkg;
	const auto &list = (*doc)["assets"].asArray();
	if (list.size() > kPackageMaxAssets) {
		setError(error, "too many logo files (" + std::to_string(list.size()) + ")");
		return std::nullopt;
	}
	std::set<std::string> paths;
	for (const auto &a : list) {
		const std::string &path = a["path"].asString();
		if (!safeAssetPath(path) || !paths.insert(path).second) {
			setError(error, "invalid logo file name in the package: " + path.substr(0, 80));
			return std::nullopt;
		}
		const std::string &data = a["data"].asString();
		if (data.size() / 4 * 3 > kPackageMaxAssetBytes) {
			setError(error, "logo larger than 15 MB: " + path);
			return std::nullopt;
		}
		auto bytes = base64Decode(data);
		if (!bytes) {
			setError(error, "damaged logo data: " + path);
			return std::nullopt;
		}
		pkg.assets.push_back(PackageAsset{path, std::move(*bytes)});
	}

	// Machine- and network-specific settings never come in with an import.
	pkg.phoneScoringWasOn = event->settings.phoneScoring.enabled;
	event->settings.phoneScoring.enabled = false;
	event->settings.customThemePath.reset();
	// Logos that point outside assets/ are dropped rather than trusted.
	for (auto &m : event->matches)
		for (Team *t : {&m.teams.a, &m.teams.b})
			t->logos.erase(std::remove_if(t->logos.begin(), t->logos.end(),
						      [](const std::string &l) { return !safeAssetPath(l); }),
				       t->logos.end());
	event->logos.erase(std::remove_if(event->logos.begin(), event->logos.end(),
					  [](const EventLogo &l) { return !safeAssetPath(l.file); }),
			   event->logos.end());
	pkg.event = std::move(*event);
	return pkg;
}

std::optional<fs::path> backupEvent(const fs::path &eventDir, std::string_view currentEventJson, std::string_view stamp,
				    std::string *error)
{
	std::error_code ec;
	fs::path dir = eventDir / "backups" / fs::u8path(std::string(stamp));
	for (int n = 2; fs::exists(dir, ec); ++n)
		dir = eventDir / "backups" / fs::u8path(std::string(stamp) + "-" + std::to_string(n));
	fs::create_directories(dir / "assets", ec);
	if (ec) {
		setError(error, "cannot create the backup folder: " + ec.message());
		return std::nullopt;
	}
	if (!writeFileAtomic(dir / "event.json", currentEventJson, error))
		return std::nullopt;
	const fs::path assets = eventDir / "assets";
	if (fs::is_directory(assets, ec)) {
		for (const auto &entry : fs::directory_iterator(assets, ec)) {
			if (!entry.is_regular_file(ec))
				continue;
			fs::copy_file(entry.path(), dir / "assets" / entry.path().filename(), fs::copy_options::overwrite_existing,
				      ec);
			if (ec) {
				setError(error, "cannot back up " + entry.path().filename().u8string() + ": " + ec.message());
				return std::nullopt;
			}
		}
	}
	return dir;
}

bool writePackageAssets(const EventPackage &pkg, const fs::path &eventDir, std::string *error)
{
	std::error_code ec;
	fs::create_directories(eventDir / "assets", ec);
	for (const auto &a : pkg.assets) {
		if (!safeAssetPath(a.path)) { // parseEventPackage already checked; never trust twice-removed data
			setError(error, "invalid logo file name: " + a.path);
			return false;
		}
		if (!writeFileAtomic(eventDir / fs::u8path(a.path), a.bytes, error))
			return false;
	}
	return true;
}

} // namespace rp
