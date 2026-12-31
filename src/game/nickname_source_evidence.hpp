#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>

// A cached IL2CPP object from a heap sweep is weaker evidence of current
// ownership than a reference through the spectator roster. Prefer the latter
// and suppress disputed actors instead of assigning the first string found.
namespace nickname_source_evidence {
struct Candidate {
    uint64_t props = 0;
    std::string name;
    bool roster_linked = false;
    bool disputed = false;
};
using Registry = std::unordered_map<int, Candidate>;

inline bool observe(Registry& registry, int actor, uint64_t props,
                    const std::string& name, bool roster_linked) {
    if (actor < 1 || actor > 64 || !props || name.empty()) return false;
    auto it = registry.find(actor);
    if (it == registry.end()) {
        registry.emplace(actor, Candidate{props, name, roster_linked, false});
        return true;
    }
    Candidate& current = it->second;
    if (roster_linked && !current.roster_linked) {
        current = Candidate{props, name, true, false};
        return true;
    }
    if (!roster_linked && current.roster_linked) return false;
    if (current.props != props || current.name != name) {
        current.disputed = true;
        return false;
    }
    return !current.disputed;
}

inline const Candidate* resolved(const Registry& registry, int actor) {
    const auto it = registry.find(actor);
    return it != registry.end() && !it->second.disputed ? &it->second : nullptr;
}
} // namespace nickname_source_evidence
