// Event export / import: one ".rallypoint" file holding the whole event (teams, players, rules,
// queue, scores, logs, settings) plus the logo images it uses, base64-encoded in JSON — no zip
// library needed. Pure C++ (no Qt / OBS). Everything here does blocking file I/O: call it from a
// worker thread, never from the OBS UI thread.
#pragma once

#include "../model/event.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rp {

constexpr const char *kPackageFormat = "rallypoint-event";
constexpr int kPackageVersion = 1;

// Limits on import, so a broken or hostile file can't fill the disk.
constexpr std::size_t kPackageMaxBytes = 100u * 1024u * 1024u;
constexpr std::size_t kPackageMaxAssets = 64;
constexpr std::size_t kPackageMaxAssetBytes = 15u * 1024u * 1024u;

struct PackageAsset {
	std::string path; // event-relative, always "assets/<name>.<image ext>"
	std::string bytes;
};

struct EventPackage {
	Event event;
	std::vector<PackageAsset> assets;
	bool phoneScoringWasOn = false; // turned off on import: an import never opens a LAN port
};

// Every logo path the event uses (team logos in every match + event logos), de-duplicated.
std::vector<std::string> referencedAssets(const Event &event);

// Builds the package text. Logos that are missing on disk are skipped and listed in `missing`.
std::optional<std::string> buildEventPackage(const Event &event, const std::filesystem::path &eventDir,
					     std::vector<std::string> *missing = nullptr, std::string *error = nullptr);

// Parses and validates a package. Rejects other formats, newer versions, bad asset paths
// (anything but "assets/<file>.<image ext>"), oversize content and invalid events.
// Clears machine-specific / network settings: phone scoring off, no custom theme folder.
std::optional<EventPackage> parseEventPackage(std::string_view text, std::string *error = nullptr);

// Copies the current event folder's event.json + assets/ into
// `<eventDir>/backups/<stamp>/`, using `currentEventJson` for event.json (the in-memory event,
// newer than the file while an autosave is pending). Returns the backup folder.
std::optional<std::filesystem::path> backupEvent(const std::filesystem::path &eventDir,
						 std::string_view currentEventJson, std::string_view stamp,
						 std::string *error = nullptr);

// Writes the package's logo files into `<eventDir>/assets/` (event.json is written by the
// Session that takes over the imported event).
bool writePackageAssets(const EventPackage &pkg, const std::filesystem::path &eventDir, std::string *error = nullptr);

// Base64 (RFC 4648, with padding). decode returns nullopt on invalid input.
std::string base64Encode(std::string_view bytes);
std::optional<std::string> base64Decode(std::string_view text);

} // namespace rp
