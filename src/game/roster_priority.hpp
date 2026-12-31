#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

// Order for the overlay snapshot, not an ownership detector.
// Only a known local flag can take the first slot. No actor is promoted to
// local merely because its pointer or team looks plausible.
namespace roster_priority {
// Preserve a verified local actor in a bounded registry window, even if it
// appears late in the network-store array. This does not infer ownership.
template<class Actor>
void append_bounded(std::vector<Actor>& actors, const Actor& actor, size_t limit) {
    if (!limit || !actor.object) return;
    if (actor.local) {
        const auto previous = std::find_if(actors.begin(), actors.end(),
            [](const Actor& a) { return a.local; });
        if (previous != actors.end()) {
            if (previous->world != actor.world) *previous = actor;
            return;
        }
        if (actors.size() == limit) actors.pop_back();
        actors.insert(actors.begin(), actor);
    } else if (actors.size() < limit) actors.push_back(actor);
}

template<class Actor>
std::vector<uint64_t> select_objects(const std::vector<Actor>& actors,
                                     uint64_t active_world,
                                     size_t limit) {
    std::vector<uint64_t> selected;
    if (!limit) return selected;
    selected.reserve(std::min(limit, actors.size()));
    for (int pass = 0; pass < 2 && selected.size() < limit; ++pass) {
        for (const Actor& actor : actors) {
            if (active_world && actor.world != active_world) continue;
            if ((pass == 0) != actor.local || !actor.object) continue;
            if (std::find(selected.begin(), selected.end(), actor.object) != selected.end()) continue;
            selected.push_back(actor.object);
            if (selected.size() == limit) break;
        }
    }
    return selected;
}
} // namespace roster_priority
