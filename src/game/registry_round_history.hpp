#pragma once
// Remember a few validated heap mappings from the SAME process. Across
// matches the registry may move back to a mapping that was valid earlier.
// Promote only exact, currently mapped ranges; never reuse object pointers.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace registry_round_history {
struct Range { std::uint64_t begin{}, end{}; };
class History {
    std::vector<Range> recent_;
public:
    static constexpr std::size_t kCapacity = 3;
    void reset() { recent_.clear(); }
    std::size_t size() const { return recent_.size(); }
    void remember(std::uint64_t begin, std::uint64_t end) {
        if (!begin || end <= begin) return;
        recent_.erase(std::remove_if(recent_.begin(), recent_.end(),
            [&](const Range& r) { return r.begin == begin && r.end == end; }), recent_.end());
        recent_.insert(recent_.begin(), {begin, end});
        if (recent_.size() > kCapacity) recent_.resize(kCapacity);
    }
    // Recent successful regions are hints, NOT fixed targets. Promote only
    // their short edge probes, preserving the interleaved scan of all other
    // live mappings. Large stale regions must never monopolize rediscovery.
    template<class Map>
    std::vector<Map> prioritize(const std::vector<Map>& segments,
                                const std::vector<Map>& available,
                                std::uint64_t edge_depth_bytes = 1ULL * 1024 * 1024) const {
        std::vector<std::size_t> favored;
        std::vector<unsigned char> visited(segments.size(), 0);
        for (const auto& history : recent_) {
            auto found = std::find_if(available.begin(), available.end(),
                [&](const Map& m) { return m.begin == history.begin && m.end == history.end; });
            if (found == available.end()) continue;  // mapping moved/unmapped
            const auto span = found->end - found->begin;
            const auto left_depth = std::min(edge_depth_bytes, (span + 1) / 2);
            const auto right_depth = std::min(edge_depth_bytes, span - left_depth);
            for (std::size_t i = 0; i < segments.size(); ++i) {
                if (visited[i]) continue;
                const auto& segment = segments[i];
                if (segment.begin < found->begin || segment.end > found->end) continue;
                const bool in_left = segment.end <= found->begin + left_depth;
                const bool in_right = segment.begin >= found->end - right_depth;
                if (!in_left && !in_right) continue;
                visited[i] = 1;
                favored.push_back(i);
            }
        }
        std::vector<Map> ordered;
        ordered.reserve(segments.size());
        for (const std::size_t i : favored) ordered.push_back(segments[i]);
        for (std::size_t i = 0; i < segments.size(); ++i)
            if (!visited[i]) ordered.push_back(segments[i]);
        return ordered;
    }
};

// Confirmed population loss at 12 s is too early to destroy a structurally
// valid registry in the middle of a round transition. This grace is based
// on the LAST fresh populated roster, never on an arbitrary class pointer.
inline bool hold_during_empty_transition(bool structurally_valid,
                                        bool previously_populated,
                                        long long age_since_live_ms) {
    constexpr long long kGraceMs = 30000;
    return structurally_valid && previously_populated &&
           age_since_live_ms >= 0 && age_since_live_ms < kGraceMs;
}
} // namespace registry_round_history
