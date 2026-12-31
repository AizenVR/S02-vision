#pragma once
// 1.1.0 ARM64 external, read-only bone acquisition.
// Replaces the historical Wolsaw BipedMap field scan: the old offset family
// belongs to another build and never produced a validated joint in the AL log.
// Resolve the dump-profile jgi Model part and its Unity Transform, then
// classify a bounded ancestry chain from REAL live transforms off the UI and
// off the orientation writer. Classification is geometric, not an exact
// HumanBodyBones enum lookup; never label an estimated height as validated.
#include "silent_bone_geometry.hpp"
#include "silent_bone_hierarchy.hpp"
#include "../game/player.hpp"
#include "../game/game.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace silent_bone_reader {
constexpr float kEstimates[5] = {1.67f, 1.46f, 1.25f, 1.00f, .85f};
struct Scene {
    int pid{-1};
    uint64_t epoch{}, entries{}, parents_address{};
    long long refreshed_ms{};
    std::vector<int> parents, first, children;
};
struct Cache {
    int pid{-1};
    uint64_t epoch{}, object{}, entries{}, parents_address{};
    uint32_t network_id{};
    std::array<int, 5> joints{{-1,-1,-1,-1,-1}};
    long long next_probe_ms{};
};

inline bool scene_ready(Scene& scene, uint64_t entries, uint64_t parents, int root,
                        long long now, int pid, uint64_t epoch) {
    if (!obj_ptr(entries) || !obj_ptr(parents) || root < 0 || root > 8192) return false;
    if (scene.pid == pid && scene.epoch == epoch && scene.entries == entries &&
        scene.parents_address == parents && root < int(scene.parents.size()) &&
        now - scene.refreshed_ms < 12000) return true;
    Scene next;
    next.pid = pid; next.epoch = epoch; next.entries = entries;
    next.parents_address = parents; next.refreshed_ms = now;
    // This transform decoder only accepts indices <= 8192. The previous
    // 262144-element scan walked far outside that supported index range,
    // potentially including unrelated mapped memory. Read at most 8193
    // indices, in small readable chunks; the table has no managed length.
    constexpr int kChunk = 256, kMaximum = 8193;
    for (int i = 0; i < kMaximum; i += kChunk) {
        const size_t start = next.parents.size();
        const int take = std::min(kChunk, kMaximum - i);
        next.parents.resize(start + size_t(take));
        if (!mem_read(parents + uint64_t(i) * sizeof(int),
                      next.parents.data() + start, size_t(take) * sizeof(int))) {
            next.parents.resize(start);
            break;
        }
    }
    const int count = int(next.parents.size());
    if (count <= root || count <= 0) return false;
    next.first.assign(size_t(count)+1, 0);
    for (int i = 0; i < count; ++i) {
        const int parent = next.parents[size_t(i)];
        if (parent >= 0 && parent < count && parent != i)
            ++next.first[size_t(parent)+1];
    }
    for (int i = 0; i < count; ++i)
        next.first[size_t(i)+1] += next.first[size_t(i)];
    next.children.assign(size_t(next.first.back()), 0);
    std::vector<int> at(next.first.begin(), next.first.end()-1);
    for (int i = 0; i < count; ++i) {
        const int parent = next.parents[size_t(i)];
        if (parent >= 0 && parent < count && parent != i)
            next.children[size_t(at[size_t(parent)]++)] = i;
    }
    scene = std::move(next);
    return true;
}

inline bool live_point(const Scene& scene, int idx, const Vector3& root,
                       Vector3& result) {
    if (idx < 0 || idx >= int(scene.parents.size()) ||
        !player::world_pos_by_index_live(idx, scene.entries, scene.parents.data(),
                                          int(scene.parents.size()), result)) return false;
    const float dx = result.x - root.x, dz = result.z - root.z;
    return silent_bone_geometry::finite_world(result) &&
        dx*dx+dz*dz < 2.4f*2.4f && result.y-root.y >= -.55f &&
        result.y-root.y < 2.8f;
}

inline bool investigate(uint64_t object, uint32_t net_id, const Vector3& root,
                        Cache& cache, Scene& scene, long long now, uint64_t epoch, int pid) {
    cache.next_probe_ms = now + 6500; // no repeated deep scans each frame
    const auto& layout = player::g_transform_layout;
    if (layout.pid != pid || layout.data_offset < 0 || layout.index_offset < 0) {
        static thread_local long long last_layout_log = 0;
        if (diag::every(last_layout_log, 6500))
            diag::log("SILENTBONE", "target=%u success=0 reason=transform-layout-unavailable pid=%d cached_pid=%d",
                      net_id, pid, layout.pid);
        return false;
    }

    // Use the matching 1.1.0 Model TypeInfo + jgi::transform first.
    // The older Nexura PlayerManager/BipedMap path is not used.
    std::vector<uint64_t> candidate_transforms;
    const uint64_t model_class = class_at(v100::model_typeinfo);
    const uint64_t model = obj_ptr(model_class) ? player::find_part(object, model_class) : 0;
    if (obj_ptr(model)) {
        const uint64_t managed = rpm<uint64_t>(model + v100::model_transform);
        if (obj_ptr(managed)) candidate_transforms.push_back(managed);
    }
    for (uint64_t candidate : player::cached_transform_candidates(object)) {
        if (obj_ptr(candidate) &&
            std::find(candidate_transforms.begin(), candidate_transforms.end(), candidate) ==
                candidate_transforms.end()) candidate_transforms.push_back(candidate);
    }
    int attempts = 0, candidates = 0, scene_ok = 0, window_ok = 0;
    int too_large = 0, too_small = 0, decoded_nodes = 0, chain_rejected = 0;
    for (uint64_t managed : candidate_transforms) {
        if (++attempts > 5) break;
        const uint64_t native = rpm<uint64_t>(managed + v100::unity_cached_ptr);
        if (!obj_ptr(native)) continue;
        const uint64_t data = rpm<uint64_t>(native + uint64_t(layout.data_offset));
        const int index = rpm<int>(native + uint64_t(layout.index_offset));
        const uint64_t entries = obj_ptr(data) ? rpm<uint64_t>(data + uint64_t(layout.entries_offset)) : 0;
        const uint64_t parents = obj_ptr(data) ? rpm<uint64_t>(data + uint64_t(layout.parents_offset)) : 0;
        if (!scene_ready(scene, entries, parents, index, now, pid, epoch)) continue;
        ++scene_ok;

        // The original traversal only searched descendants of the managed
        // Transform. It can be a LEAF (for example an attachment), so zero
        // nodes were found even though its parents led to a valid model rig.
        // Walk a few ancestors, testing the smallest bounded subtree first.
        const auto roots = silent_bone_hierarchy::ancestors(scene.parents, index, 9);
        for (int search_root : roots) {
            std::vector<int> pending;
            if (!silent_bone_hierarchy::descendants(scene.first, scene.children,
                                                    search_root, 340, pending)) {
                ++too_large;
                continue;
            }
            if (pending.size() < 6) { ++too_small; continue; }
            ++window_ok;
            std::vector<silent_bone_geometry::Node> nodes;
            nodes.reserve(pending.size());
            for (int node : pending) {
                Vector3 point;
                if (live_point(scene, node, root, point))
                    nodes.push_back({node, scene.parents[size_t(node)], point});
            }
            decoded_nodes = std::max(decoded_nodes, int(nodes.size()));
            candidates = std::max(candidates, int(pending.size()));
            const auto chain = silent_bone_geometry::select_chain(nodes, root);
            if (!chain.valid) { ++chain_rejected; continue; }
            cache.entries = entries;
            cache.parents_address = parents;
            cache.joints = chain.indices;
            diag::log("SILENTBONE", "source=unity-hierarchy-inferred target=%u matched=%d nodes=%d model=%d anchor=%d root=%d",
                      net_id, chain.matched, int(nodes.size()), int(obj_ptr(model)), index, search_root);
            return true;
        }
    }
    static thread_local long long last_failed_log = 0;
    if (diag::every(last_failed_log, 6500))
        diag::log("SILENTBONE", "source=unity-hierarchy-inferred target=%u success=0 roots=%d scene=%d windows=%d nodes=%d decoded=%d oversize=%d small=%d no_chain=%d layout=%x/%x",
                  net_id, attempts, scene_ok, window_ok, candidates, decoded_nodes,
                  too_large, too_small, chain_rejected, layout.data_offset, layout.index_offset);
    return false;
}

inline bool sample(uint64_t object, uint32_t net_id, const Vector3& root,
                   int bone, Vector3& out) {
    static thread_local Cache cache;
    static thread_local Scene scene;
    auto& memory = memv2::engine();
    const uint64_t epoch = memory.epoch();
    const int pid = memory.pid();
    if (!obj_ptr(object) || !net_id || bone < 0 || bone >= 5 ||
        !player::plausible_world_position(root)) return false;
    uint32_t current_id = 0;
    if (!memory.read_value(object + v100::net_object_id, current_id) ||
        current_id != net_id) return false;
    if (cache.pid != pid || cache.epoch != epoch || cache.object != object ||
        cache.network_id != net_id) {
        cache = Cache{}; cache.pid = pid; cache.epoch = epoch;
        cache.object = object; cache.network_id = net_id;
    }
    const long long now = diag::now_ms();
    if (cache.joints[size_t(bone)] >= 0 &&
        scene.entries == cache.entries && scene.parents_address == cache.parents_address &&
        scene.pid == pid && scene.epoch == epoch &&
        live_point(scene, cache.joints[size_t(bone)], root, out) &&
        silent_bone_geometry::close_height(out, root, bone)) return true;
    // Model respawn and movement changes must invalidate all cached indices.
    cache.joints.fill(-1);
    if (now < cache.next_probe_ms) return false;
    // Only the dedicated bone worker performs deep transform discovery.
    if (player::g_transform_layout.pid != pid ||
        player::g_transform_layout_epoch != epoch ||
        player::g_transform_layout.data_offset < 0)
        (void)player::position(object);
    if (!investigate(object, net_id, root, cache, scene, now, epoch, pid)) return false;
    if (cache.joints[size_t(bone)] < 0 ||
        !live_point(scene, cache.joints[size_t(bone)], root, out) ||
        !silent_bone_geometry::close_height(out, root, bone)) return false;
    uint32_t after_id = 0;
    return memory.read_value(object + v100::net_object_id, after_id) && after_id == net_id;
}
} // namespace silent_bone_reader
