#pragma once

#include "rig_render_policy.hpp"
#include <cstddef>

// Match the AL 1.0.168 time-budgeted skeleton sampler. Low-memory status
// must not silently disable bones or restrict them to the nearest actors.
// The worker remains asynchronous and has a fixed 8 ms *between-actors*
// budget. An individual read can still overrun the budget.
namespace rig_load_policy {
inline constexpr long long kInitialSubmitIntervalMs = rig_render_policy::kSubmitIntervalMs;
inline constexpr std::size_t kMaximumActorsPerBatch = rig_render_policy::kBatchCapacity;
inline constexpr long long kWorkBudgetMs = rig_render_policy::kWorkBudgetMs;

inline long long interval_after_work(long long worker_ms) noexcept {
    return rig_render_policy::next_interval(worker_ms);
}

inline bool can_sample(bool /*memory_pressure*/) noexcept {
    return true;
}
} // namespace rig_load_policy
