#pragma once
// A temporary absence of the local flag is not evidence that a valid and
// populated NetObject registry has become obsolete. Recovery can resume from
// the existing registry without rescanning the full heap.
#include <cstdint>
#include <cstddef>
namespace registry_resilience {
struct Health {
    static constexpr unsigned kInvalidConfirmations = 3;
    int pid = -1;
    uint64_t lib = 0;
    unsigned misses = 0;
    long long first_failure_ms = -1;
    static constexpr long long kTransientGraceMs = 2000;
    void reset() { *this = Health{}; }
    bool failure(int current_pid, uint64_t current_lib) {
        if (pid != current_pid || lib != current_lib) {
            pid = current_pid;
            lib = current_lib;
            misses = 0;
            first_failure_ms = -1;
        }
        if (misses < kInvalidConfirmations) ++misses;
        return misses >= kInvalidConfirmations;
    }
    // Multiple invalid snapshots can occur within a single round transition.
    // Do not discard an otherwise-known registry until failures persist in time.
    bool failure_sustained(int current_pid, uint64_t current_lib,
                           long long now_ms) {
        const bool confirmed_count = failure(current_pid, current_lib);
        if (first_failure_ms < 0 || now_ms < first_failure_ms)
            first_failure_ms = now_ms;
        return confirmed_count && now_ms - first_failure_ms >= kTransientGraceMs;
    }
    void success(int current_pid, uint64_t current_lib) {
        pid = current_pid;
        lib = current_lib;
        misses = 0;
        first_failure_ms = -1;
    }
};

// A previously validated heap can be larger than the per-slice read budget.
// Resume over it in bounded, non-overlapping windows instead of skipping it.
struct RegionProbe {
    int pid = -1;
    uint64_t lib = 0, begin = 0, end = 0, next = 0;
    void reset() { *this = RegionProbe{}; }
    bool window(int current_pid, uint64_t current_lib,
                uint64_t region_begin, uint64_t region_end, std::size_t cap,
                uint64_t& address, std::size_t& length) {
        if (region_end <= region_begin || cap < 16) return false;
        const uint64_t aligned_cap = static_cast<uint64_t>(cap & ~std::size_t(7));
        if (!aligned_cap) return false;
        if (pid != current_pid || lib != current_lib ||
            begin != region_begin || end != region_end ||
            next < region_begin || next >= region_end) {
            pid = current_pid; lib = current_lib;
            begin = region_begin; end = region_end; next = begin;
        }
        address = next;
        const uint64_t remaining = end - next;
        length = static_cast<std::size_t>((remaining < aligned_cap ? remaining : aligned_cap) & ~uint64_t(7));
        if (length < 16) { next = begin; return false; }
        next += length;
        if (next >= end) next = begin;
        return true;
    }
};
inline bool preserve_on_local_gap(bool missing_local_only,
                                  bool registry_valid, bool roster_populated) {
    return missing_local_only && registry_valid && roster_populated;
}
}
