#pragma once
#include <algorithm>
#include <cstddef>

namespace rig_render_policy {
// The render rate and the pose producer rate are deliberately independent.
inline constexpr long long kSubmitIntervalMs = 16;
inline constexpr long long kHealthyRigIntervalMs = 60;
inline constexpr std::size_t kActorsPerBatch = 2;
inline constexpr long long kMinPoseAgeMs = 240;
inline constexpr long long kMaxPoseAgeMs = 1400;
inline constexpr long long kSchedulingSlackMs = 100;
inline constexpr long long kWorkBudgetMs = 12;
inline constexpr std::size_t kBatchCapacity = 16;
// Slow work gets extra breathing room instead of running continuously.
inline long long next_interval(long long worker_ms) noexcept {
    return std::clamp(worker_ms * 2, kSubmitIntervalMs, 60LL);
}
// A time-limited worker may process only one actor from a two-actor request.
// TTL must reflect *completed* throughput, not the optimistic request size.
// The bound still expires poses when new acquisitions stop.
struct BatchThroughput {
    std::size_t actors_per_batch{1};
    unsigned consecutive_full_batches{};

    void observe(std::size_t requested, std::size_t completed) noexcept {
        if (requested < 2) return; // A one-actor request gives no rate evidence.
        if (completed < requested) {
            actors_per_batch=1;
            consecutive_full_batches=0;
        } else if (completed >= 2) {
            consecutive_full_batches=std::min(consecutive_full_batches+1,3u);
            if (consecutive_full_batches>=3) actors_per_batch=2;
        }
    }
    void reset() noexcept { *this=BatchThroughput{}; }
};
inline long long pose_age_limit(std::size_t count,
                                long long interval_ms=kHealthyRigIntervalMs,
                                std::size_t completed_per_batch=kActorsPerBatch) noexcept {
    const std::size_t actors=std::clamp<std::size_t>(count,1,16);
    const auto capacity=std::clamp<std::size_t>(completed_per_batch,1,kActorsPerBatch);
    const long long batches=static_cast<long long>((actors+capacity-1)/capacity);
    const long long interval=std::clamp(interval_ms,kHealthyRigIntervalMs,320LL);
    return std::clamp(batches*interval+kSchedulingSlackMs,
                      kMinPoseAgeMs,kMaxPoseAgeMs);
}
inline bool fresh(long long sampled,long long now,std::size_t count,
                  long long interval_ms=kHealthyRigIntervalMs,
                  std::size_t completed_per_batch=kActorsPerBatch) noexcept {
    return sampled>0 && now>=sampled &&
           now-sampled<=pose_age_limit(count,interval_ms,completed_per_batch);
}
inline bool submit_due(long long previous,long long now,long long interval=kSubmitIntervalMs) noexcept {
    return now>0 && (previous<=0 || (now>=previous && now-previous>=interval));
}
}
