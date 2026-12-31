#pragma once

// Explicit asynchronous discovery lifecycle. Only an accepted registry
// enters Hold. Hold has no timer: the scanner stays asleep indefinitely
// while lightweight roster snapshots confirm that the address still works.
// A confirmed failure or a process/library change leaves Hold.
#include <atomic>
#include <cstdint>

namespace registry_scan_lifecycle {
enum class Phase : std::uint8_t { Searching, Holding, Recovering };
inline const char* phase_name(Phase phase) noexcept {
    switch (phase) {
        case Phase::Searching: return "searching";
        case Phase::Holding: return "holding";
        case Phase::Recovering: return "recovering";
    }
    return "unknown";
}
class State {
    std::atomic<Phase> phase_{Phase::Searching};
    std::atomic<std::uint64_t> registry_{0};
    std::atomic<long long> held_since_ms_{0};
public:
    bool holding() const noexcept {
        return phase_.load(std::memory_order_acquire) == Phase::Holding;
    }
    Phase phase() const noexcept { return phase_.load(std::memory_order_acquire); }
    std::uint64_t held_registry() const noexcept {
        return holding() ? registry_.load(std::memory_order_acquire) : 0;
    }
    long long held_since_ms() const noexcept {
        return holding() ? held_since_ms_.load(std::memory_order_acquire) : 0;
    }
    void acquired(std::uint64_t registry, long long now_ms) noexcept {
        registry_.store(registry, std::memory_order_relaxed);
        held_since_ms_.store(now_ms, std::memory_order_relaxed);
        phase_.store(Phase::Holding, std::memory_order_release);
    }
    // A recovery request is explicit and follows the existing sustained
    // structural/roster failure policy; an empty frame alone does not call it.
    void invalidate() noexcept {
        const Phase previous = phase_.load(std::memory_order_acquire);
        if (previous == Phase::Holding)
            phase_.store(Phase::Recovering, std::memory_order_release);
    }
    void reset() noexcept {
        phase_.store(Phase::Searching, std::memory_order_release);
        registry_.store(0, std::memory_order_relaxed);
        held_since_ms_.store(0, std::memory_order_relaxed);
    }
};
} // namespace registry_scan_lifecycle
