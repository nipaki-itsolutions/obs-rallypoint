#include "file_io.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <fstream>
#include <system_error>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace rp {

namespace {

void setError(std::string *error, std::string msg)
{
	if (error)
		*error = std::move(msg);
}

#ifdef _WIN32
std::string lastErrorText(const char *what)
{
	return std::string(what) + " failed (Windows error " + std::to_string(GetLastError()) + ")";
}
#endif

} // namespace

bool writeFileAtomic(const fs::path &path, std::string_view data, std::string *error)
{
	fs::path tmp = path;
	tmp += ".tmp";

#ifdef _WIN32
	HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) {
		setError(error, lastErrorText("CreateFile"));
		return false;
	}
	std::size_t off = 0;
	while (off < data.size()) {
		const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(data.size() - off, 1u << 20));
		DWORD written = 0;
		if (!WriteFile(h, data.data() + off, chunk, &written, nullptr) || written == 0) {
			setError(error, lastErrorText("WriteFile"));
			CloseHandle(h);
			DeleteFileW(tmp.c_str());
			return false;
		}
		off += written;
	}
	if (!FlushFileBuffers(h)) {
		setError(error, lastErrorText("FlushFileBuffers"));
		CloseHandle(h);
		DeleteFileW(tmp.c_str());
		return false;
	}
	CloseHandle(h);
	// Antivirus, backup and sync tools can hold the target open for a moment: retry briefly.
	for (int attempt = 0;; ++attempt) {
		if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			return true;
		if (attempt >= 20) {
			setError(error, lastErrorText("MoveFileEx"));
			DeleteFileW(tmp.c_str());
			return false;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(25));
	}
#else
	const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		setError(error, std::string("open failed: ") + std::strerror(errno));
		return false;
	}
	std::size_t off = 0;
	while (off < data.size()) {
		const ssize_t n = ::write(fd, data.data() + off, data.size() - off);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			setError(error, std::string("write failed: ") + std::strerror(errno));
			::close(fd);
			::unlink(tmp.c_str());
			return false;
		}
		off += static_cast<std::size_t>(n);
	}
	if (::fsync(fd) != 0) {
		setError(error, std::string("fsync failed: ") + std::strerror(errno));
		::close(fd);
		::unlink(tmp.c_str());
		return false;
	}
	::close(fd);
	if (::rename(tmp.c_str(), path.c_str()) != 0) {
		setError(error, std::string("rename failed: ") + std::strerror(errno));
		::unlink(tmp.c_str());
		return false;
	}
	const fs::path dir = path.has_parent_path() ? path.parent_path() : fs::path(".");
	const int dfd = ::open(dir.c_str(), O_RDONLY);
	if (dfd >= 0) {
		::fsync(dfd);
		::close(dfd);
	}
	return true;
#endif
}

std::optional<std::string> readFile(const fs::path &path, std::string *error)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		setError(error, "cannot open " + path.u8string());
		return std::nullopt;
	}
	std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	if (in.bad()) {
		setError(error, "read error " + path.u8string());
		return std::nullopt;
	}
	return data;
}

std::string slugify(std::string_view s)
{
	std::string out;
	bool dash = false;
	for (const char ch : s) {
		const auto c = static_cast<unsigned char>(ch);
		if (std::isalnum(c) && c < 0x80) {
			out += static_cast<char>(std::tolower(c));
			dash = false;
		} else if (!out.empty() && !dash) {
			out += '-';
			dash = true;
		}
		if (out.size() >= 40)
			break;
	}
	while (!out.empty() && out.back() == '-')
		out.pop_back();
	return out.empty() ? "logo" : out;
}

namespace {

bool sameContent(const fs::path &a, const fs::path &b)
{
	std::error_code ec;
	if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec)
		return false;
	std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
	std::array<char, 8192> ba{}, bb{};
	while (fa && fb) {
		fa.read(ba.data(), ba.size());
		fb.read(bb.data(), bb.size());
		if (fa.gcount() != fb.gcount() ||
		    !std::equal(ba.begin(), ba.begin() + fa.gcount(), bb.begin()))
			return false;
	}
	return fa.eof() && fb.eof();
}

std::string lowerExt(const fs::path &p)
{
	std::string ext = p.extension().u8string();
	std::transform(ext.begin(), ext.end(), ext.begin(),
		       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return ext;
}

bool isImageExt(const std::string &ext)
{
	static const char *const kExts[] = {".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"};
	return std::any_of(std::begin(kExts), std::end(kExts), [&](const char *e) { return ext == e; });
}

} // namespace

std::optional<std::string> copyLogoIntoEvent(const fs::path &eventDir, const fs::path &source, std::string_view baseName,
					     std::string *error)
{
	std::error_code ec;
	const std::string ext = lowerExt(source);
	if (!isImageExt(ext)) {
		setError(error, "unsupported image type");
		return std::nullopt;
	}
	if (!fs::is_regular_file(source, ec)) {
		setError(error, "logo file not found");
		return std::nullopt;
	}
	const fs::path assets = eventDir / "assets";
	fs::create_directories(assets, ec);
	if (ec) {
		setError(error, "cannot create assets folder: " + ec.message());
		return std::nullopt;
	}

	// Already inside this event's assets folder: just reference it.
	const fs::path canonSrc = fs::weakly_canonical(source, ec);
	const fs::path canonAssets = fs::weakly_canonical(assets, ec);
	if (!ec && canonSrc.parent_path() == canonAssets)
		return "assets/" + canonSrc.filename().u8string();

	const std::string slug = slugify(baseName);
	for (int n = 1; n < 1000; ++n) {
		const std::string name = slug + (n == 1 ? "" : "-" + std::to_string(n)) + ext;
		const fs::path dest = assets / fs::u8path(name);
		if (fs::exists(dest, ec)) {
			if (sameContent(source, dest))
				return "assets/" + name;
			continue;
		}
		fs::path tmp = dest;
		tmp += ".tmp";
		fs::copy_file(source, tmp, fs::copy_options::overwrite_existing, ec);
		if (!ec)
			fs::rename(tmp, dest, ec);
		if (ec) {
			fs::remove(tmp, ec);
			setError(error, "copy failed: " + ec.message());
			return std::nullopt;
		}
		return "assets/" + name;
	}
	setError(error, "too many logos with the same name");
	return std::nullopt;
}

std::optional<fs::path> resolveAssetPath(const fs::path &eventDir, std::string_view relative)
{
	if (relative.empty() || relative.find('\0') != std::string_view::npos)
		return std::nullopt;
	std::error_code ec;
	const fs::path assets = fs::weakly_canonical(eventDir / "assets", ec);
	if (ec)
		return std::nullopt;
	std::string_view rel = relative;
	if (rel.substr(0, 7) == "assets/")
		rel.remove_prefix(7);
	const fs::path candidate = fs::weakly_canonical(assets / fs::u8path(std::string(rel)), ec);
	if (ec)
		return std::nullopt;
	// Must be a direct child of assets/ — no traversal, no sub-folders.
	if (candidate.parent_path() != assets)
		return std::nullopt;
	return candidate;
}

} // namespace rp
