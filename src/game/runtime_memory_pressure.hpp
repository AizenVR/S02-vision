#pragma once

#include <cstdint>
#include <cstdio>

// Host-memory budget shared by expensive background readers. Unknown memory
// is not treated as available: it preserves the previous pressure state.
namespace runtime_memory_pressure {
inline constexpr std::int64_t kStartKb = 384 * 1024;
inline constexpr std::int64_t kEndKb = 512 * 1024;
inline constexpr std::int64_t kProbeMs = 2000;

inline bool active_with_limits(bool previous, std::int64_t available_kb,
                               std::int64_t start_kb, std::int64_t end_kb) noexcept {
    if (available_kb < 0) return previous;
    return previous ? available_kb < end_kb : available_kb < start_kb;
}

inline bool active(bool previous, std::int64_t available_kb) noexcept {
    return active_with_limits(previous, available_kb, kStartKb, kEndKb);
}

inline bool probe_due(std::int64_t previous_ms, std::int64_t now_ms) noexcept {
    return previous_ms <= 0 || now_ms < previous_ms ||
           now_ms - previous_ms >= kProbeMs;
}

inline long available_kb() noexcept {
    FILE* file = std::fopen("/proc/meminfo", "r");
    if (!file) return -1;
    char line[192];
    long amount = -1;
    while (std::fgets(line, sizeof(line), file)) {
        if (std::sscanf(line, "MemAvailable: %ld kB", &amount) == 1) break;
    }
    std::fclose(file);
    return amount;
}

struct Gate {
    std::int64_t last_probe_ms = 0;
    long last_available_kb = -1;
    bool pressured = false;
    std::int64_t start_kb = kStartKb;
    std::int64_t end_kb = kEndKb;

    constexpr Gate(std::int64_t start = kStartKb,
                   std::int64_t end = kEndKb) noexcept
        : start_kb(start), end_kb(end) {}

    bool update(std::int64_t now_ms) noexcept {
        if (probe_due(last_probe_ms, now_ms)) {
            last_probe_ms = now_ms;
            last_available_kb = available_kb();
            pressured = active_with_limits(pressured, last_available_kb, start_kb, end_kb);
        }
        return pressured;
    }

    // Deterministic adapter for tests and synthetic memory snapshots.
    bool observe(std::int64_t now_ms, long sample_kb) noexcept {
        last_probe_ms = now_ms;
        last_available_kb = sample_kb;
        pressured = active_with_limits(pressured, sample_kb, start_kb, end_kb);
        return pressured;
    }

    void reset() noexcept {
        last_probe_ms = 0;
        last_available_kb = -1;
        pressured = false;
    }
};
} // namespace runtime_memory_pressure
