#pragma once
// Bounded, non-blocking producer/consumer for real memory jobs.
// Work executes on a single thread, results are published by move, and a
// newer pending request replaces an older one rather than growing a queue.
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <atomic>

namespace memv2 {
template <class Input, class Output>
class LatestPipeline {
public:
    using Work = std::function<Output(const Input&)>;
    explicit LatestPipeline(Work work) : work_(std::move(work)) {}
    LatestPipeline(const LatestPipeline&) = delete;
    LatestPipeline& operator=(const LatestPipeline&) = delete;
    ~LatestPipeline() { shutdown(); }

    // Never block the graphics thread for long. Retry briefly because a pure
    // try_lock can drop the newest ESP request/result under short contention.
    bool submit(Input request) {
        std::unique_lock<std::mutex> lock(mu_, std::defer_lock);
        if (!lock_briefly(lock) || stopping_) return false;
        if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
        pending_.reset(new Input(std::move(request)));
        cv_.notify_one();
        return true;
    }
    bool poll(Output& output) {
        std::unique_lock<std::mutex> lock(mu_, std::defer_lock);
        if (!lock_briefly(lock) || !ready_) return false;
        output = std::move(*ready_);
        ready_.reset();
        return true;
    }
    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mu_);
            stopping_ = true;
            pending_.reset();
            ready_.reset();
        }
        cv_.notify_all();
        if (thread_.joinable()) thread_.join();
        {
            std::lock_guard<std::mutex> lock(mu_);
            stopping_ = false;
        }
        busy_.store(false, std::memory_order_release);
    }
    bool busy() const noexcept { return busy_.load(std::memory_order_acquire); }
    uint64_t failure_count() const noexcept { return failures_.load(std::memory_order_acquire); }
private:
    static bool lock_briefly(std::unique_lock<std::mutex>& lock) {
        for (int attempt = 0; attempt != 8; ++attempt) {
            if (lock.try_lock()) return true;
            std::this_thread::yield();
        }
        return false;
    }
    void run() {
        for (;;) {
            std::unique_ptr<Input> input;
            {
                std::unique_lock<std::mutex> lock(mu_);
                cv_.wait(lock, [this] { return stopping_ || !!pending_; });
                if (stopping_) return;
                input = std::move(pending_);
                busy_.store(true, std::memory_order_release);
            }
            try {
                // No UI state, ImGui calls or mutable game caches in work_.
                Output output = work_(*input);
                std::lock_guard<std::mutex> lock(mu_);
                busy_.store(false, std::memory_order_release);
                if (stopping_) return;
                ready_.reset(new Output(std::move(output)));
            } catch (...) {
                busy_.store(false, std::memory_order_release);
                failures_.fetch_add(1, std::memory_order_acq_rel);
            }
        }
    }
    Work work_;
    std::mutex mu_;
    std::condition_variable cv_;
    std::thread thread_;
    bool stopping_ = false;
    std::unique_ptr<Input> pending_;
    std::unique_ptr<Output> ready_;
    std::atomic<bool> busy_{false};
    std::atomic<uint64_t> failures_{0};
};
} // namespace memv2
