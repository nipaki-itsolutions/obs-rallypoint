// File helpers. All of these do blocking I/O: call them from worker threads,
// never from the OBS UI thread.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace rp {

// Writes `data` to `<path>.tmp`, flushes it to disk, then atomically replaces `path`.
// A power cut leaves either the old or the new file, never a torn one.
bool writeFileAtomic(const std::filesystem::path &path, std::string_view data, std::string *error = nullptr);

std::optional<std::string> readFile(const std::filesystem::path &path, std::string *error = nullptr);

// Copies a logo into `<eventDir>/assets/` and returns its event-relative path
// ("assets/<name>.<ext>", forward slashes). Re-uses an identical existing copy;
// otherwise picks a free name. Rejects non-image extensions.
std::optional<std::string> copyLogoIntoEvent(const std::filesystem::path &eventDir,
					     const std::filesystem::path &source, std::string_view baseName,
					     std::string *error = nullptr);

// Resolves an event-relative asset path ("assets/x.png") to an absolute path,
// refusing anything that escapes `<eventDir>/assets/` (used by the HTTP server).
std::optional<std::filesystem::path> resolveAssetPath(const std::filesystem::path &eventDir, std::string_view relative);

// Lower-case, [a-z0-9-] only, max 40 chars; "logo" if nothing is left.
std::string slugify(std::string_view s);

} // namespace rp
