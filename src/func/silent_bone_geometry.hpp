#pragma once
// Geometric classification of REAL Unity Transform hierarchy nodes.
// A match is a plausible same-ancestry transform, not proof of the semantic
// HumanBodyBones name. No memory access or game-specific pointer guesses.
#include "../other/vector3.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <unordered_map>
#include <vector>

namespace silent_bone_geometry {
struct Node {
    int index = -1;
    int parent = -1;
    Vector3 point{};
};
struct Chain {
    std::array<int, 5> indices{{-1, -1, -1, -1, -1}};
    int matched = 0;
    bool valid = false;
};
inline bool finite_world(const Vector3& p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
        std::fabs(p.x) <= 10000.f && std::fabs(p.y) <= 10000.f && std::fabs(p.z) <= 10000.f;
}
inline bool close_height(const Vector3& p, const Vector3& root, int part) noexcept {
    constexpr float heights[5] = {1.65f, 1.43f, 1.23f, 1.04f, .83f};
    constexpr float tolerances[5] = {.33f, .30f, .30f, .30f, .37f};
    if (part < 0 || part >= 5 || !finite_world(root) || !finite_world(p)) return false;
    const float dx = p.x - root.x, dz = p.z - root.z;
    return dx*dx+dz*dz < .78f*.78f &&
        std::fabs((p.y-root.y) - heights[part]) <= tolerances[part];
}
inline Chain select_chain(const std::vector<Node>& nodes, const Vector3& root) {
    Chain result{};
    if (!finite_world(root) || nodes.size() < 6 || nodes.size() > 340) return result;
    std::unordered_map<int, const Node*> by_id;
    by_id.reserve(nodes.size());
    for (const Node& node : nodes) {
        if (node.index < 0 || node.index == node.parent || !finite_world(node.point))
            continue;
        by_id.emplace(node.index, &node);
    }
    float best_score = std::numeric_limits<float>::infinity();
    for (const Node& head : nodes) {
        if (!close_height(head.point, root, 0) || head.point.y-root.y < 1.55f) continue;
        Chain candidate{};
        candidate.indices[0] = head.index;
        candidate.matched = 1;
        float score = std::fabs(head.point.y-root.y-1.65f);
        int parent = head.parent;
        for (int steps = 0; steps < 65 && parent >= 0; ++steps) {
            const auto found = by_id.find(parent);
            if (found == by_id.end()) break;
            const Node& node = *found->second;
            for (int part = 1; part < 5; ++part) {
                if (candidate.indices[part] >= 0 || !close_height(node.point, root, part)) continue;
                candidate.indices[part] = node.index;
                score += std::fabs((node.point.y-root.y) -
                          (part == 1 ? 1.43f : part == 2 ? 1.23f : part == 3 ? 1.04f : .83f));
                ++candidate.matched;
                break;
            }
            if (node.parent == parent) break;
            parent = node.parent;
        }
        // At least head/neck/chest and one lower torso joint on one real chain.
        if (candidate.matched < 4 || candidate.indices[1] < 0 || candidate.indices[2] < 0)
            continue;
        if (candidate.matched > result.matched ||
            (candidate.matched == result.matched && score < best_score)) {
            result = candidate;
            result.valid = true;
            best_score = score;
        }
    }
    return result;
}
} // namespace silent_bone_geometry
