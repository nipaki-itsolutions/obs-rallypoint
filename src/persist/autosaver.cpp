#include "autosaver.hpp"

#include "file_io.hpp"

namespace rp {

Autosaver::Autosaver(std::filesystem::path path, ErrorFn onError)
	: path_(std::move(path)), onError_(std::move(onError)), worker_([this] { run(); })
{
}

Autosaver::~Autosaver()
{
	{
		std::lock_guard<std::mutex> lk(mu_);
		stop_ = true;
	}
	cv_.notify_all();
	if (worker_.joinable())
		worker_.join();
}

void Autosaver::submit(std::string document)
{
	submitProducer([doc = std::move(document)]() mutable { return std::move(doc); });
}

void Autosaver::submitProducer(std::function<std::string()> produce)
{
	{
		std::lock_guard<std::mutex> lk(mu_);
		pending_ = std::move(produce);
		++submitted_;
	}
	cv_.notify_one();
}

bool Autosaver::flush(std::chrono::milliseconds timeout)
{
	std::unique_lock<std::mutex> lk(mu_);
	const std::uint64_t target = submitted_;
	return doneCv_.wait_for(lk, timeout, [&] { return written_ >= target; });
}

std::uint64_t Autosaver::writesCompleted() const
{
	std::lock_guard<std::mutex> lk(mu_);
	return writes_;
}

std::uint64_t Autosaver::failures() const
{
	std::lock_guard<std::mutex> lk(mu_);
	return failures_;
}

void Autosaver::run()
{
	std::unique_lock<std::mutex> lk(mu_);
	for (;;) {
		cv_.wait(lk, [&] { return stop_ || static_cast<bool>(pending_); });
		if (!pending_) {
			if (stop_)
				return;
			continue;
		}
		std::function<std::string()> produce = std::move(pending_);
		pending_ = nullptr;
		const std::uint64_t gen = submitted_;
		lk.unlock();

		std::string error;
		bool ok = false;
		try {
			const std::string doc = produce();
			ok = writeFileAtomic(path_, doc, &error);
		} catch (const std::exception &e) {
			error = std::string("could not build the event file: ") + e.what();
		} catch (...) {
			error = "could not build the event file";
		}
		if (!ok && onError_) {
			try {
				onError_(error);
			} catch (...) {
				// Never let a callback take down the save thread.
			}
		}

		lk.lock();
		if (ok)
			++writes_;
		else
			++failures_;
		written_ = gen;
		doneCv_.notify_all();
		// Loop: if stop_ was set while writing, a pending document is still written first.
	}
}

} // namespace rp
