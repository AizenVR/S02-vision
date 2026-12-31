#pragma once

// Hand off a map-refresh request from the UI to the sole scanner worker.
// A second request arriving during a refresh remains pending for next pass.
#include <atomic>
namespace registry_scan_refresh {
class Signal {
    std::atomic<bool> pending_{false};
public:
    void request() noexcept { pending_.store(true, std::memory_order_release); }
    bool consume() noexcept { return pending_.exchange(false, std::memory_order_acq_rel); }
    void reset() noexcept { pending_.store(false, std::memory_order_release); }
};
} // namespace registry_scan_refresh
