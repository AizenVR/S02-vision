#pragma once

#include <cstddef>
#include <deque>
#include <mutex>
#include <vector>

namespace touch {

struct RawEvent {
    std::size_t device = 0;
    float x = 0.0f;
    float y = 0.0f;
    bool down = false;
};

// Device readers publish immutable events; only the render thread drains them.
// Bounding the queue prevents an inactive renderer from accumulating input.
class EventQueue {
public:
    static constexpr std::size_t kMaxPending = 128;

    void push(RawEvent event) {
        std::lock_guard<std::mutex> guard(mutex_);
        if (pending_.size() >= kMaxPending) pending_.pop_front();
        pending_.push_back(event);
    }

    std::vector<RawEvent> drain() {
        std::lock_guard<std::mutex> guard(mutex_);
        std::vector<RawEvent> result;
        result.reserve(pending_.size());
        while (!pending_.empty()) {
            result.push_back(pending_.front());
            pending_.pop_front();
        }
        return result;
    }

    void clear() {
        std::lock_guard<std::mutex> guard(mutex_);
        pending_.clear();
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> guard(mutex_);
        return pending_.size();
    }

private:
    mutable std::mutex mutex_;
    std::deque<RawEvent> pending_;
};

} // namespace touch
