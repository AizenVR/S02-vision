#pragma once

#include "vibehack_aim_core.hpp"
#include <algorithm>
#include <vector>

// Pure target ordering. The query adapter must return true only for a verified
// unobstructed ray; missing geometry and failed reads must never return true.
namespace aim_visibility_priority {
struct Result {
    vibehack_aim::Candidate target{};
    bool present = false;
    unsigned clear = 0;
    unsigned blocked = 0;
    unsigned unknown = 0;
    unsigned rays = 0;
};

template <class Query>
Result select(std::vector<vibehack_aim::Candidate>& candidates,
              const vibehack_aim::TargetMode& mode, bool geometry_ready,
              Query&& query, std::uint32_t locked_id = 0) {
    Result out{};
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
        [&mode](const vibehack_aim::Candidate& candidate) {
            return !vibehack_aim::valid(candidate, mode);
        }), candidates.end());
    if (candidates.empty()) return out;
    if (!geometry_ready) {
        out.unknown = static_cast<unsigned>(candidates.size());
        return out;
    }
    // Stable ordering keeps earlier player snapshots first on exact ties.
    // Testing the best candidate first lets us stop after the first clear ray
    // without changing which target the selected target priority chooses.
    std::stable_sort(candidates.begin(), candidates.end(),
        [&mode, locked_id](const vibehack_aim::Candidate& a,
                           const vibehack_aim::Candidate& b) {
            if (locked_id && a.id != b.id &&
                (a.id == locked_id || b.id == locked_id))
                return a.id == locked_id;
            return vibehack_aim::preferable(a, b, mode);
        });
    for (const auto& candidate : candidates) {
        ++out.rays;
        if (!query(candidate)) {
            ++out.blocked;
            continue;
        }
        ++out.clear;
        out.target = candidate;
        out.present = true;
        break;
    }
    return out;
}
} // namespace aim_visibility_priority
