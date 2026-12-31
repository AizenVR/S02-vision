#pragma once

#include <cstdint>

// Static map geometry is expensive to decode from a running Unity process.
// Refresh it periodically, not on every frame/second. An unsuccessful read
// is fail-closed and retried sooner; stale geometry is never used indefinitely.
namespace native_awall_refresh_policy {
inline constexpr std::int64_t kHealthyRefreshMs = 10000;
inline constexpr std::int64_t kRetryRefreshMs = 2500;
inline constexpr std::int64_t kVerifiedLifetimeMs = 20000;
inline constexpr std::int64_t kSceneProbeMs = 1500;
inline bool refresh_due(bool running, bool ready, std::int64_t last_attempt,
                        std::int64_t now) noexcept {
    // Refresh is paced by the worker and scene lifetime, not RAM thresholds.
    if (running) return false;
    if (last_attempt <= 0 || now < last_attempt) return true;
    const auto interval = ready ? kHealthyRefreshMs : kRetryRefreshMs;
    return now - last_attempt >= interval;
}

inline bool expired(bool ready, std::int64_t last_success,
                    std::int64_t now) noexcept {
    return ready && (last_success <= 0 || now < last_success ||
                     now - last_success >= kVerifiedLifetimeMs);
}

// A failed asynchronous refresh does not invalidate a still-current snapshot.
// Session/scene identity must be checked by the owner before this predicate.
// Once the bounded lifetime expires, fail closed until a new verified load.
inline bool retain_after_failed_refresh(bool prior_ready,
                                        std::int64_t last_success,
                                        std::int64_t now) noexcept {
    return prior_ready && !expired(true, last_success, now);
}
} // namespace native_awall_refresh_policy
