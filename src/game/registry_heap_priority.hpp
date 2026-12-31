#pragma once
#include <cstdint>

// Full-coverage, read-only discovery order for the registry singleton.
// Evidence: the latest 1.0.130 session placed the validated registry in a
// 1 MiB anonymous writable mapping, but a heap-size-only ranking placed it
// behind 942 MiB of unrelated memory. Older sessions used 34 MiB heaps.
// Try small mappings first, then retain the historical 32-40 MiB priority.
// The rank ONLY changes order. It must never remove mappings from the scan.
namespace registry_heap_priority {
inline int rank(std::uint64_t bytes) {
    constexpr std::uint64_t MiB = 1024ULL * 1024;
    // Small managed-heap segments observed in the most recent session.
    if (bytes >= MiB / 2 && bytes <= 2 * MiB) return 0;
    // Historical validated locations: 34 MiB GC heaps.
    if (bytes >= 32 * MiB && bytes <= 40 * MiB) return 1;
    if (bytes >= 8 * MiB && bytes < 32 * MiB) return 2;
    if (bytes > 2 * MiB && bytes < 8 * MiB) return 3;
    if (bytes > 40 * MiB && bytes <= 64 * MiB) return 4;
    return 5;
}
} // namespace registry_heap_priority
