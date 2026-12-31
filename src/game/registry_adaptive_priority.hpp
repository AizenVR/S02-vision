#pragma once

#include "registry_scan_order.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

// Evidence-based, process-local scan scheduling. Only a fully validated
// registry supplies training data. This does not infer a class address,
// expand permissions, or omit eligible bytes from a sweep.
namespace registry_adaptive_priority {
inline constexpr std::size_t kHistoryCapacity = 4;
inline constexpr std::size_t kMaxEarlyWindows = 12;
inline constexpr std::uint64_t kWindowRadiusBytes = 128ULL * 1024;
inline constexpr std::uint64_t kRelocatedEdgeProbeBytes = 256ULL * 1024;
inline constexpr unsigned kStaleSweepLimit = 3;

struct Observation {
    std::uint64_t region_begin{};
    std::uint64_t region_end{};
    std::uint64_t relative_offset{};
};

class Learner {
    std::array<Observation, kHistoryCapacity> recent_{};
    std::size_t count_ = 0;
    unsigned unsuccessful_sweeps_ = 0;

    static std::uint64_t distance(std::uint64_t a, std::uint64_t b) {
        return a > b ? a - b : b - a;
    }

public:
    void reset() {
        recent_ = {};
        count_ = 0;
        unsuccessful_sweeps_ = 0;
    }

    std::size_t learned_regions() const { return count_; }
    unsigned unsuccessful_sweeps() const { return unsuccessful_sweeps_; }

    // Called after exact class/store/roster checks pass. The owning map must
    // come from the current /proc/maps snapshot, never from stale addresses.
    bool remember(std::uint64_t registry, std::uint64_t begin, std::uint64_t end) {
        if (begin >= end || registry < begin || registry >= end || (registry & 7))
            return false;
        const Observation fresh{begin, end, registry - begin};
        std::size_t previous = count_;
        for (std::size_t i = 0; i < count_; ++i) {
            if (recent_[i].region_begin == begin && recent_[i].region_end == end) {
                previous = i;
                break;
            }
        }
        if (previous < count_) {
            for (std::size_t i = previous; i > 0; --i) recent_[i] = recent_[i - 1];
        } else {
            const std::size_t top = std::min(count_, kHistoryCapacity - 1);
            for (std::size_t i = top; i > 0; --i) recent_[i] = recent_[i - 1];
            if (count_ < kHistoryCapacity) ++count_;
        }
        recent_[0] = fresh;
        unsuccessful_sweeps_ = 0;
        return true;
    }

    // Fully unsuccessful sweeps reduce trust in the hints. Stale hints are
    // automatically ignored; the normal, complete search remains active.
    void note_unsuccessful_sweep() {
        if (unsuccessful_sweeps_ < kStaleSweepLimit + 1) ++unsuccessful_sweeps_;
    }

    template<class Map>
    std::vector<Map> prioritize(const std::vector<Map>& plan,
                                const std::vector<Map>& primary,
                                const std::vector<Map>& deferred = {}) const {
        if (count_ == 0 || unsuccessful_sweeps_ > kStaleSweepLimit || plan.empty())
            return plan;
        std::vector<std::uint64_t> targets;
        targets.reserve(kMaxEarlyWindows);
        auto add = [&](std::uint64_t address) {
            if (targets.size() >= kMaxEarlyWindows) return;
            // Nearby observations share a single early window.
            for (const auto old : targets)
                if (distance(old, address) <= kWindowRadiusBytes) return;
            targets.push_back(address);
        };
        for (std::size_t h = 0; h < count_ && targets.size() < kMaxEarlyWindows; ++h) {
            const Observation& o = recent_[h];
            const auto span = o.region_end - o.region_begin;
            if (!span || o.relative_offset >= span) continue;
            // Exact same mapping: promote the known interior location. Old
            // code promoted only its edges, often missing a valid middle hit.
            bool exact = false;
            for (const auto* available : {&primary, &deferred}) {
                for (const auto& map : *available) {
                    if (map.begin == o.region_begin && map.end == o.region_end) {
                        add(map.begin + o.relative_offset);
                        exact = true;
                        break;
                    }
                }
                if (exact) break;
            }
            // After two complete misses, stop guessing relocated heaps.
            if (unsuccessful_sweeps_ >= 2) continue;
            struct Candidate {
                std::uint64_t address, error, proximity, begin, end;
            };
            std::vector<Candidate> similar;
            for (const auto* available : {&primary, &deferred}) {
                for (const auto& map : *available) {
                    if (map.end <= map.begin ||
                        (map.begin == o.region_begin && map.end == o.region_end)) continue;
                    const auto size = map.end - map.begin;
                    const auto error = distance(size, span);
                    const auto tolerance = std::max<std::uint64_t>(256ULL * 1024, span / 8);
                    if (error > tolerance) continue;
                    // The proportion is calculated without multiplication
                    // overflow, and the candidate stays within its mapping.
                    const auto scale = static_cast<long double>(o.relative_offset) /
                                       static_cast<long double>(span);
                    auto offset = static_cast<std::uint64_t>(scale * size);
                    if (offset >= size) offset = size - 1;
                    similar.push_back({(map.begin + offset) & ~std::uint64_t{7}, error,
                                       distance(map.begin, o.region_begin), map.begin, map.end});
                }
            }
            std::sort(similar.begin(), similar.end(), [](const Candidate& a, const Candidate& b) {
                if (a.error != b.error) return a.error < b.error;
                return a.proximity < b.proximity;
            });
            // A moved registry can switch from the END of one 16 MiB heap
            // to the BEGINNING of another, as the latest session did. Keep
            // the relative-position guess, then test two short edge windows
            // in each of at most two similarly sized current mappings.
            // These are order-only hints, not additional reads or exclusions.
            const std::size_t limit = std::min<std::size_t>(2, similar.size());
            for (std::size_t i = 0; i < limit; ++i) {
                const auto& candidate = similar[i];
                add(candidate.address);
                const auto bytes = candidate.end - candidate.begin;
                if (bytes > 2 * kRelocatedEdgeProbeBytes) {
                    add(candidate.begin + kRelocatedEdgeProbeBytes);
                    add(candidate.end - kRelocatedEdgeProbeBytes);
                }
            }
        }
        // Reorder by splitting existing plan segments. Apply in reverse so
        // the most recent validated target retains highest priority.
        std::vector<Map> reordered = plan;
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
            reordered = registry_scan_order::promote_window(reordered, *it,
                                                            kWindowRadiusBytes);
        return reordered;
    }
};
} // namespace registry_adaptive_priority
