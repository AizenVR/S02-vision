#pragma once

#include <cstdint>

// Remote memory is sampled on a bounded cadence; validated snapshots are
// reused by every intervening render frame. Rendering never advances a scan.
namespace frame_snapshot_policy {
inline constexpr long long kAimSampleMs = 32;
inline constexpr long long kEspSampleMs = 25;
inline constexpr long long kCameraSampleMs = 16;

inline constexpr long long interval(bool aim_enabled) noexcept {
    return aim_enabled ? kAimSampleMs : kEspSampleMs;
}

inline constexpr long long camera_interval() noexcept {
    return kCameraSampleMs;
}

class Cadence {
    long long previous_ms_ = 0;
    long long next_ms_ = 0;
    long long active_interval_ms_ = 0;
    bool initialized_ = false;
public:
    bool due(long long now_ms, bool aim_enabled) noexcept {
        return due_interval(now_ms, interval(aim_enabled));
    }
    bool due_interval(long long now_ms, long long requested_interval) noexcept {
        if (now_ms < 0 || requested_interval <= 0) return false;
        if (!initialized_ || requested_interval != active_interval_ms_ ||
            now_ms < previous_ms_ || now_ms >= next_ms_) {
            previous_ms_ = now_ms;
            next_ms_ = now_ms + requested_interval;
            active_interval_ms_ = requested_interval;
            initialized_ = true;
            return true;
        }
        return false;
    }
    void reset() noexcept {
        previous_ms_ = next_ms_ = active_interval_ms_ = 0;
        initialized_ = false;
    }
};
}  // namespace frame_snapshot_policy
