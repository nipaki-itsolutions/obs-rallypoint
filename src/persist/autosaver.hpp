// Background writer for the event file. submit() never blocks on disk: it hands the
// document (or a function that builds it) to a worker thread. If several saves queue up
// while a write is in progress only the newest is written (each one is a complete document),
// so with submitProducer() the skipped ones are never even serialized.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace rp {

class Autosaver {
public:
	// Called on the worker thread. Marshal to the UI thread before touching widgets.
	using ErrorFn = std::function<void(const std::string &message)>;

	explicit Autosaver(std::filesystem::path path, ErrorFn onError = {});
	~Autosaver(); // writes anything still pending, then joins
	Autosaver(const Autosaver &) = delete;
	Autosaver &operator=(const Autosaver &) = delete;

	void submit(std::string document);
	// `produce` runs on the worker thread and must only touch data it owns (e.g. a snapshot).
	void submitProducer(std::function<std::string()> produce);
	// Blocks until everything submitted so far is on disk (or the timeout passes).
	bool flush(std::chrono::milliseconds timeout = std::chrono::seconds(5));

	const std::filesystem::path &path() const noexcept { return path_; }
	std::uint64_t writesCompleted() const;
	std::uint64_t failures() const;

private:
	void run();

	std::filesystem::path path_;
	ErrorFn onError_;
	mutable std::mutex mu_;
	std::condition_variable cv_;
	std::condition_variable doneCv_;
	std::function<std::string()> pending_; // empty = nothing pending
	std::uint64_t submitted_ = 0; // generation of the newest submitted document
	std::uint64_t written_ = 0;   // generation of the newest document handled (written or failed)
	std::uint64_t writes_ = 0;
	std::uint64_t failures_ = 0;
	bool stop_ = false;
	std::thread worker_;
};

} // namespace rp
