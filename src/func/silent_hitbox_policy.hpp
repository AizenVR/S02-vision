#pragma once
// Dump-derived HumanBodyBones IDs and conservative structural validation.
// A semantic hitbox region is NOT a measured world-space hit point.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace silent_hitbox_policy {
inline constexpr int kHead = 10, kNeck = 9, kChest = 8, kUpperChest = 54,
                     kSpine = 7, kHips = 0;
inline constexpr std::size_t kMaxEntries = 48;
inline bool known_bone(int value) noexcept { return value >= 0 && value < 55; }
inline bool matching_region(int selector, int value) noexcept {
    switch (selector) {
        case 0: return value == kHead;
        case 1: return value == kNeck;
        case 2: return value == kChest || value == kUpperChest;
        case 3: return value == kSpine;
        case 4: return value == kHips;
        default: return false;
    }
}
struct Candidate {
    int bone{-1};
    std::uint64_t component{}, component_native{}, component_klass{}, collider{}, collider_native{};
};
struct Result {
    bool coherent{false}, matched{false};
    int matched_bone{-1};
    std::uint64_t collider{};
    std::size_t inspected{}, valid{}, unique_bones{};
};
inline bool plausible_address(std::uint64_t p) noexcept {
    return p >= 0x100000000ULL && p < 0x800000000000ULL;
}
inline Result select(const std::vector<Candidate>& candidates, int selector) {
    Result result{};
    result.inspected = candidates.size();
    if (selector < 0 || selector > 4 || candidates.size() < 2 ||
        candidates.size() > kMaxEntries) return result;
    std::array<bool, 55> seen{};
    std::uint64_t consistent_klass = 0;
    bool mixed_klasses = false;
    for (const Candidate& c : candidates) {
        if (!known_bone(c.bone) || !plausible_address(c.component) ||
            !plausible_address(c.component_native) ||
            !plausible_address(c.component_klass) ||
            !plausible_address(c.collider) ||
            !plausible_address(c.collider_native)) continue;
        if (!consistent_klass) consistent_klass = c.component_klass;
        if (c.component_klass != consistent_klass) mixed_klasses = true;
        ++result.valid;
        if (!seen[std::size_t(c.bone)]) {
            seen[std::size_t(c.bone)] = true;
            ++result.unique_bones;
        }
        if (!result.matched && matching_region(selector, c.bone)) {
            result.matched = true;
            result.matched_bone = c.bone;
            result.collider = c.collider;
        }
    }
    // An IL2CPP array must contain compatible HitBoxCollider objects.
    // Two distinct regions and a single object class guard against a random
    // field being mistaken for a hitbox array in an incompatible dump.
    result.coherent = !mixed_klasses && result.valid >= 2 && result.unique_bones >= 2;
    if (!result.coherent) {
        result.matched = false;
        result.collider = 0;
        result.matched_bone = -1;
    }
    return result;
}
} // namespace silent_hitbox_policy
