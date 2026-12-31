#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Port of the component-container name discovery idea from the supplied esp.cpp.
// Keeps the source's two approaches (+0x40 owner link and managed-string fields)
// but requires an exact actor match for the direct path, rejects ambiguous
// generic results, and bounds remote dereferences on the render thread.
namespace nickname_component_port {
struct Result {
    std::string name;
    uint64_t string_ref = 0; // stable source for a confirming second read
    unsigned arrays = 0;
    unsigned components = 0;
    unsigned owner_links = 0;
    unsigned strings = 0;
    unsigned candidates = 0;
    unsigned total_components = 0;
    unsigned window_start = 0;
    bool direct = false;
    bool actor_matched = false;
};

template <typename ReadPointer, typename ReadInt, typename DecodeString,
          typename IsPointer, typename AcceptName>
Result find(uint64_t player, int expected_actor, ReadPointer ptr, ReadInt integer,
            DecodeString decode, IsPointer plausible, AcceptName accept,
            uint64_t scan_pass = 0) {
    Result result;
    if (!plausible(player) || expected_actor < 1 || expected_actor > 64) return result;
    const uint64_t container = ptr(player + 0x20);
    if (!plausible(container)) return result;

    // The first port stopped after the first 24 components of a player.
    // Many legitimate name-bearing components live later in the arrays. Visit
    // a different bounded window on each failed refresh, never scanning all
    // remote objects on the render/input thread.
    struct ArrayInfo { uint64_t object; uint64_t count; };
    std::vector<ArrayInfo> arrays;
    uint64_t total = 0;
    for (uint64_t off = 0x10; off <= 0x38; off += 8) {
        const uint64_t array = ptr(container + off);
        if (!plausible(array)) continue;
        const uint64_t count = ptr(array + 0x18);
        if (count == 0 || count > 256) continue;
        arrays.push_back({array, count});
        total += count;
        ++result.arrays;
    }
    if (total == 0) return result;
    result.total_components = static_cast<unsigned>(total);
    constexpr uint64_t kWindow = 24;
    const uint64_t start = (scan_pass * kWindow) % total;
    result.window_start = static_cast<unsigned>(start);
    std::vector<uint64_t> components;
    components.reserve(kWindow);
    for (uint64_t checked = 0; checked < std::min<uint64_t>(total, kWindow); ++checked) {
        uint64_t index = (start + checked) % total;
        for (const ArrayInfo& arr : arrays) {
            if (index < arr.count) {
                const uint64_t comp = ptr(arr.object + 0x20 + index * 8);
                if (plausible(comp)) {
                    bool duplicate = false;
                    for (uint64_t seen : components) if (seen == comp) { duplicate = true; break; }
                    if (!duplicate) components.push_back(comp);
                }
                break;
            }
            index -= arr.count;
        }
    }
    result.components = static_cast<unsigned>(components.size());
    // Accept exact actor links immediately. For builds where the owner field
    // uses an internal ID rather than the network actor index, collect the
    // owner-linked names inside *this player's* component container and only
    // accept a unique candidate. This mirrors the user's working ESP source
    // without accepting the first unrelated string we encounter.
    struct NamedRef { std::string name; uint64_t ref = 0; };
    std::vector<NamedRef> owner_candidates;
    for (uint64_t comp : components) {
        const uint64_t owner = ptr(comp + 0x40);
        if (!plausible(owner)) continue;
        const int source_actor = integer(owner + 0x18);
        if (source_actor <= 0 || source_actor >= 10000) continue;
        const uint64_t name_ref = ptr(owner + 0x20);
        if (!plausible(name_ref)) continue;
        std::string name = decode(name_ref);
        if (!accept(name)) continue;
        ++result.owner_links;
        ++result.strings;
        if (source_actor == expected_actor) {
            result.name = std::move(name);
            result.string_ref = name_ref;
            result.direct = true;
            result.actor_matched = true;
            result.candidates = 1;
            return result;
        }
        // A component explicitly pointing to ANOTHER network actor is
        // not evidence that its name belongs to expected_actor. The old
        // unique-owner fallback copied the local name to an enemy here.
        if (source_actor >= 1 && source_actor <= 64 &&
            source_actor != expected_actor) continue;
        bool duplicate = false;
        for (const auto& seen : owner_candidates) if (seen.name == name) { duplicate = true; break; }
        if (!duplicate) owner_candidates.push_back({std::move(name), name_ref});
    }
    // A linked owner is a stronger source than raw component string fields,
    // but should not be trusted when several different labels are present.
    if (owner_candidates.size() == 1) {
        result.name = std::move(owner_candidates.front().name);
        result.string_ref = owner_candidates.front().ref;
        result.direct = true;
        result.candidates = 1;
        return result;
    }
    if (owner_candidates.size() > 1) {
        result.candidates = static_cast<unsigned>(owner_candidates.size());
        return result;
    }

    // Generic string fallback is NOT attached to the 24-component window:
    // the old 120-field budget was exhausted on the first four components,
    // while the next retry skipped ahead by all 24. Some name fields were
    // therefore unreachable forever. Walk the full (component, field)
    // coordinate space in nonoverlapping slices of 120 slots per retry.
    constexpr uint64_t kFieldCount = 30; // offsets 0x10..0xF8 inclusive
    constexpr uint64_t kReadBudget = 120;
    const uint64_t field_space = total * kFieldCount;
    const uint64_t field_start = (scan_pass * kReadBudget) % field_space;
    std::vector<NamedRef> names;
    for (uint64_t step = 0; step < std::min<uint64_t>(field_space, kReadBudget); ++step) {
        const uint64_t slot = (field_start + step) % field_space;
        uint64_t index = slot / kFieldCount;
        const uint64_t off = 0x10 + (slot % kFieldCount) * 8;
        for (const ArrayInfo& arr : arrays) {
            if (index < arr.count) {
                const uint64_t comp = ptr(arr.object + 0x20 + index * 8);
                if (plausible(comp)) {
                    const uint64_t ref = ptr(comp + off);
                    if (plausible(ref)) {
                        std::string candidate = decode(ref);
                        if (accept(candidate)) {
                            ++result.strings;
                            bool duplicate = false;
                            for (const auto& seen : names) if (seen.name == candidate) {
                                duplicate = true; break;
                            }
                            if (!duplicate) names.push_back({std::move(candidate), ref});
                        }
                    }
                }
                break;
            }
            index -= arr.count;
        }
        if (names.size() > 1) break;
    }
    result.candidates = static_cast<unsigned>(names.size());
    if (names.size() == 1) {
        result.name = std::move(names.front().name);
        result.string_ref = names.front().ref;
    }
    return result;
}
} // namespace nickname_component_port
