#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

// Process-local discovery plan. Never assume a registry lives in a mapping of
// any particular size or address. Sample the edges of EVERY eligible mapping
// in bounded, interleaved waves, then visit all remaining bytes exactly once.
namespace registry_scan_order {
template<class Map> struct Plan {
    std::vector<Map> segments;
    std::size_t prefix_ranges = 0;
    std::size_t suffix_ranges = 0;
    std::size_t middle_ranges = 0;
    std::size_t waves = 0;
    std::uint64_t prefix_bytes = 0;
    std::uint64_t suffix_bytes = 0;
    std::uint64_t middle_bytes = 0;
    std::size_t stratified_ranges = 0;
    std::uint64_t stratified_bytes = 0;
};

template<class Map>
Plan<Map> build(const std::vector<Map>& maps,
                std::uint64_t stripe_bytes = 256ULL * 1024,
                std::uint64_t edge_depth_bytes = 1ULL * 1024 * 1024) {
    Plan<Map> result;
    if (!stripe_bytes || !edge_depth_bytes) return result;
    const std::uint64_t depth = std::max(stripe_bytes, edge_depth_bytes);
    const std::uint64_t wave_count = 1 + (depth - 1) / stripe_bytes;
    result.waves = static_cast<std::size_t>(wave_count);
    result.segments.reserve(maps.size() * (2 * result.waves + 1));
    struct Slice {
        const Map* map;
        std::uint64_t left_depth, right_depth;
    };
    std::vector<Slice> valid;
    valid.reserve(maps.size());
    for (const auto& map : maps) {
        if (map.end <= map.begin) continue;
        const std::uint64_t span = map.end - map.begin;
        // Split small mappings in two, never overlapping the edge probes.
        const std::uint64_t left = std::min(depth, (span + 1) / 2);
        const std::uint64_t right = std::min(depth, span - left);
        valid.push_back({&map, left, right});
    }
    for (std::uint64_t offset = 0; offset < depth; offset += stripe_bytes) {
        for (const auto& slice : valid) {
            const Map& map = *slice.map;
            if (offset < slice.left_depth) {
                const std::uint64_t length = std::min(stripe_bytes, slice.left_depth - offset);
                result.segments.push_back({map.begin + offset, map.begin + offset + length, map.writable});
                ++result.prefix_ranges;
                result.prefix_bytes += length;
            }
            if (offset < slice.right_depth) {
                const std::uint64_t length = std::min(stripe_bytes, slice.right_depth - offset);
                result.segments.push_back({map.end - offset - length, map.end - offset, map.writable});
                ++result.suffix_ranges;
                result.suffix_bytes += length;
            }
        }
    }
    for (const auto& slice : valid) {
        const Map& map = *slice.map;
        const std::uint64_t begin = map.begin + slice.left_depth;
        const std::uint64_t end = map.end - slice.right_depth;
        if (begin < end) {
            result.segments.push_back({begin, end, map.writable});
            ++result.middle_ranges;
            result.middle_bytes += end - begin;
        }
    }
    return result;
}

// A smart first pass: keep the interleaved edge waves, then try narrow
// windows at the center and quartiles of every map before reading entire
// interiors. No bytes are duplicated or skipped within one sweep.
template<class Map>
Plan<Map> build_smart(const std::vector<Map>& maps,
                      std::uint64_t stripe_bytes = 256ULL * 1024,
                      std::uint64_t edge_depth_bytes = 1ULL * 1024 * 1024) {
    auto original = build(maps, stripe_bytes, edge_depth_bytes);
    if (!stripe_bytes || original.middle_ranges == 0) return original;
    const std::size_t edge_ranges = original.segments.size() - original.middle_ranges;
    Plan<Map> smart = original;
    smart.segments.clear();
    smart.segments.reserve(original.segments.size() + original.middle_ranges * 12);
    smart.segments.insert(smart.segments.end(), original.segments.begin(),
                          original.segments.begin() + edge_ranges);
    std::array<std::vector<Map>, 5> probes;
    std::vector<Map> remainder;
    static constexpr std::array<unsigned, 5> positions{{4, 2, 6, 1, 7}};
    for (std::size_t m = edge_ranges; m < original.segments.size(); ++m) {
        const auto& middle = original.segments[m];
        const std::uint64_t span = middle.end - middle.begin;
        if (span < 2 * stripe_bytes) {
            remainder.push_back(middle);
            continue;
        }
        struct Window { std::uint64_t begin, end; unsigned priority; };
        std::vector<Window> chosen;
        chosen.reserve(positions.size());
        for (unsigned priority = 0; priority < positions.size(); ++priority) {
            const unsigned n = positions[priority];
            const std::uint64_t center = middle.begin +
                (span / 8) * n + (span % 8) * n / 8;
            std::uint64_t begin = center - std::min(center - middle.begin, stripe_bytes / 2);
            begin &= ~std::uint64_t{7};
            begin = std::max(begin, middle.begin);
            const std::uint64_t end = begin +
                std::min(stripe_bytes, middle.end - begin);
            if (end - begin < 8) continue;
            bool overlaps = false;
            for (const auto& w : chosen)
                if (begin < w.end && w.begin < end) { overlaps = true; break; }
            if (!overlaps) chosen.push_back({begin, end, priority});
        }
        std::sort(chosen.begin(), chosen.end(),
            [](const Window& a, const Window& b) {return a.begin < b.begin;});
        std::uint64_t cursor = middle.begin;
        for (const auto& w : chosen) {
            if (cursor < w.begin) remainder.push_back({cursor, w.begin, middle.writable});
            probes[w.priority].push_back({w.begin, w.end, middle.writable});
            ++smart.stratified_ranges;
            smart.stratified_bytes += w.end - w.begin;
            cursor = w.end;
        }
        if (cursor < middle.end)
            remainder.push_back({cursor, middle.end, middle.writable});
    }
    for (const auto& wave : probes)
        smart.segments.insert(smart.segments.end(), wave.begin(), wave.end());
    smart.segments.insert(smart.segments.end(), remainder.begin(), remainder.end());
    smart.middle_ranges = remainder.size();
    smart.middle_bytes -= smart.stratified_bytes;
    return smart;
}

// Brief early scouts for large anonymous maps that would otherwise be
// postponed until a complete primary sweep. Only the first few MiB are
// budgeted here; the regular deferred pass still covers the entire mapping.
template<class Map>
std::vector<Map> scouts(const std::vector<Map>& maps,
                        std::uint64_t stripe_bytes = 64ULL * 1024,
                        std::uint64_t max_bytes = 4ULL * 1024 * 1024) {
    std::vector<Map> output;
    if (!stripe_bytes || !max_bytes) return output;
    const std::array<unsigned, 3> positions{{1, 0, 2}};
    for (const unsigned position : positions) {
        for (const auto& map : maps) {
            if (map.begin >= map.end) continue;
            const std::uint64_t span = map.end - map.begin;
            const std::uint64_t size = std::min(stripe_bytes, span);
            if (size > max_bytes) return output;
            const std::uint64_t begin = position == 0 ? map.begin :
                position == 2 ? map.end - size :
                map.begin + (span - size) / 2;
            const std::uint64_t aligned = begin & ~std::uint64_t{7};
            const std::uint64_t start = std::max(aligned, map.begin);
            const std::uint64_t end = start + size;
            if (end > map.end) continue;
            bool duplicate = false;
            for (const auto& old : output)
                if (start < old.end && old.begin < end) { duplicate = true; break; }
            if (duplicate) continue;
            output.push_back({start, end, map.writable});
            max_bytes -= size;
        }
    }
    return output;
}

// Stable-pointer recovery hint: try a bounded neighborhood of the last
// validated registry address before unrelated mappings. Split segments rather
// than duplicating them, so each eligible byte is still scanned exactly once.
template<class Map>
std::vector<Map> promote_window(const std::vector<Map>& segments,
                                std::uint64_t anchor,
                                std::uint64_t radius = 256ULL * 1024) {
    if (!anchor || !radius) return segments;
    const std::uint64_t begin = anchor > radius ? anchor - radius : 0;
    const std::uint64_t end = anchor > UINT64_MAX - radius ? UINT64_MAX : anchor + radius;
    std::vector<Map> preferred, normal;
    preferred.reserve(segments.size());
    normal.reserve(segments.size() * 2);
    for (const auto& segment : segments) {
        if (segment.begin >= segment.end) continue;
        const std::uint64_t overlap_start = std::max(segment.begin, begin);
        const std::uint64_t overlap_end = std::min(segment.end, end);
        if (overlap_start >= overlap_end) {
            normal.push_back(segment);
            continue;
        }
        if (segment.begin < overlap_start)
            normal.push_back({segment.begin, overlap_start, segment.writable});
        preferred.push_back({overlap_start, overlap_end, segment.writable});
        if (overlap_end < segment.end)
            normal.push_back({overlap_end, segment.end, segment.writable});
    }
    preferred.insert(preferred.end(), normal.begin(), normal.end());
    return preferred;
}

} // namespace registry_scan_order
