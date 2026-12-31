
// ================================================================================
// Release channel: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Second channel: t.me/il2cpp_src (shit src 🧨)
// Telegram bot: t.me/imguisource_bot
// ================================================================================

#pragma once

#include "game.hpp"
#include "aim_dump_profile_110.hpp"
#include "bomb_inventory.hpp"
#include "weapon_names.hpp"
#include <cstring>
#include "../ui/cfg.hpp"
#include "../other/vector3.h"
#include <cmath>
#include <unordered_map>
#include <vector>

namespace player {
    struct TransformEntry { Vector4 position; Vector4 rotation; Vector4 scale; };
    struct TransformLayout {
        int data_offset{-1};
        int index_offset{-1};
        int entries_offset{-1};
        int parents_offset{-1};
        int pid{-1};
    };
    inline thread_local TransformLayout g_transform_layout;
    inline thread_local long long g_last_layout_probe = 0;
    inline thread_local uint64_t g_transform_layout_epoch = 0;

    inline Vector3 rotate(const Vector4& q, const Vector3& v) noexcept {
        Vector3 u(q.x, q.y, q.z);
        Vector3 uv = Vector3::Cross(u, v);
        Vector3 uuv = Vector3::Cross(u, uv);
        return v + uv * (2.f * q.w) + uuv * 2.f;
    }

    // Quaternion transforms must be unit-length before rotating positions.
    // The matrix-layout probe accepts modestly scaled input quaternions;
    // using them raw in rotate() incorrectly scales the position as well.
    inline bool normalize_quaternion(Vector4& q) noexcept;

    inline bool entry_valid(const TransformEntry& entry) noexcept {
        const float values[] = {entry.position.x, entry.position.y, entry.position.z,
            entry.rotation.x, entry.rotation.y, entry.rotation.z, entry.rotation.w,
            entry.scale.x, entry.scale.y, entry.scale.z};
        for (float value : values)
            if (!std::isfinite(value) || std::fabs(value) > 100000.f) return false;
        const float qn = entry.rotation.x * entry.rotation.x + entry.rotation.y * entry.rotation.y +
                         entry.rotation.z * entry.rotation.z + entry.rotation.w * entry.rotation.w;
        return qn > .05f && qn < 4.f && std::fabs(entry.scale.x) > .00001f &&
               std::fabs(entry.scale.y) > .00001f && std::fabs(entry.scale.z) > .00001f;
    }

    inline bool decode_transform(uint64_t native, int data_offset, int index_offset,
                                 int entries_offset, int parents_offset, Vector3& out) noexcept {
        uint64_t data = rpm<uint64_t>(native + uint64_t(data_offset));
        int index = rpm<int>(native + uint64_t(index_offset));
        if (!plausible(data) || index < 0 || index > 8192) return false;
        uint64_t entries = rpm<uint64_t>(data + uint64_t(entries_offset));
        uint64_t parents = rpm<uint64_t>(data + uint64_t(parents_offset));
        if (!plausible(entries) || !plausible(parents) || entries == parents) return false;
        TransformEntry current{};
        if (!mem_read(entries + uint64_t(index) * sizeof(TransformEntry), &current, sizeof(current)) ||
            !entry_valid(current)) return false;
        Vector3 result(current.position.x, current.position.y, current.position.z);
        int parent = rpm<int>(parents + uint64_t(index) * sizeof(int));
        int guard = 0;
        while (parent >= 0 && parent <= 8192 && guard++ < 128) {
            TransformEntry entry{};
            if (!mem_read(entries + uint64_t(parent) * sizeof(TransformEntry), &entry, sizeof(entry)) ||
                !entry_valid(entry)) return false;
            Vector4 ancestor_rotation = entry.rotation;
            if (!normalize_quaternion(ancestor_rotation)) return false;
            Vector3 scaled(result.x * entry.scale.x, result.y * entry.scale.y, result.z * entry.scale.z);
            result = rotate(ancestor_rotation, scaled) + Vector3(entry.position.x, entry.position.y, entry.position.z);
            int next = rpm<int>(parents + uint64_t(parent) * sizeof(int));
            if (next == parent) return false;
            parent = next;
        }
        if (guard >= 128 || parent < -1 || !std::isfinite(result.x) || !std::isfinite(result.y) ||
            !std::isfinite(result.z) || std::fabs(result.x) > 100000.f ||
            std::fabs(result.y) > 100000.f || std::fabs(result.z) > 100000.f) return false;
        out = result;
        return true;
    }

    // A layout is only accepted if the position it produces could be a point
    // on a map. The probe once latched onto data=+0x20 index=+0x90 and reported
    // (-73459.69, 0, 0); every player then read as (0,0,0) until it happened to
    // re-probe. Any map coordinate is far inside this bound.
    inline bool plausible_world_position(const Vector3& p) noexcept {
        for (float v : {p.x, p.y, p.z})
            if (!std::isfinite(v) || std::fabs(v) > 10000.f) return false;
        return true;
    }

    // Wrong Unity Transform guesses often decode the literal rows of an
    // identity-like matrix as (1,1,1), (0,1,1), or (0,0,0). Such values are
    // not evidence of a valid world-space transform. Reject them *before*
    // caching a layout so one false match cannot poison the whole session.
    inline bool transform_matrix_sentinel(const Vector3& p) noexcept {
        auto zero_or_one = [](float v) noexcept {
            return std::fabs(v) < 0.0001f || std::fabs(v - 1.f) < 0.0001f;
        };
        return zero_or_one(p.x) && zero_or_one(p.y) && zero_or_one(p.z);
    }

    inline bool reliable_transform_position(const Vector3& p) noexcept {
        return plausible_world_position(p) && !transform_matrix_sentinel(p);
    }

    inline bool native_transform_position(uint64_t native, Vector3& out, bool allow_layout_probe = true) noexcept {
        if (g_transform_layout.pid != proc::pid ||
            g_transform_layout_epoch != memv2::engine().epoch()) {
            g_transform_layout = {};
            g_transform_layout.pid = proc::pid;
            g_transform_layout_epoch = memv2::engine().epoch();
        }
        if (g_transform_layout.data_offset >= 0) {
            Vector3 cached{};
            const bool decoded = decode_transform(native, g_transform_layout.data_offset,
                                                  g_transform_layout.index_offset,
                                                  g_transform_layout.entries_offset,
                                                  g_transform_layout.parents_offset, cached);
            if (decoded && reliable_transform_position(cached)) {
                out = cached;
                return true;
            }
            // Stop treating a false cached matrix layout as valid forever.
            if (decoded && transform_matrix_sentinel(cached)) {
                static long long last_bad_layout_log = 0;
                if (diag::every(last_bad_layout_log, 10000))
                    diag::log("TRANSFORM", "rejecting identity-like cached transform layout");
                g_transform_layout = {};
                g_transform_layout.pid = proc::pid;
            }
        }
        Vector3 known{};
        if (decode_transform(native, 0x38, 0x40, 0x18, 0x20, known) && reliable_transform_position(known)) {
            out = known;
            g_transform_layout = {0x38, 0x40, 0x18, 0x20, proc::pid};
            return true;
        }

        // The 25 ms ESP refresh must not enter the expensive Unity hierarchy
        // layout probe on the rendering thread. Full discovery still probes.
        if (!allow_layout_probe) return false;
        const long long now = diag::now_ms();
        if (now - g_last_layout_probe < 1000) return false;
        g_last_layout_probe = now;
        diag::log("PROBE", "probing Unity 6 Transform layout native=0x%llx", (unsigned long long)native);
        for (int data_offset = 0x10; data_offset <= 0xF8; data_offset += 8) {
            uint64_t data = rpm<uint64_t>(native + uint64_t(data_offset));
            if (!plausible(data)) continue;
            uint64_t data_words[16]{};
            if (!mem_read(data, data_words, sizeof(data_words))) continue;
            for (int index_offset = 0x10; index_offset <= 0xFC; index_offset += 4) {
                int index = rpm<int>(native + uint64_t(index_offset));
                if (index < 0 || index > 8192) continue;
                for (int entries_i = 0; entries_i < 16; ++entries_i) {
                    if (!plausible(data_words[entries_i])) continue;
                    for (int parents_i = 0; parents_i < 16; ++parents_i) {
                        if (parents_i == entries_i || !plausible(data_words[parents_i])) continue;
                        Vector3 candidate{};
                        if (!decode_transform(native, data_offset, index_offset,
                                              entries_i * 8, parents_i * 8, candidate)) continue;
                        if (std::fabs(candidate.x) <= .001f && std::fabs(candidate.y) <= .001f &&
                            std::fabs(candidate.z) <= .001f) continue;
                        // Reject a layout that decodes to a point no map has.
                        // Without this the probe latched data=+0x20 index=+0x90
                        // on a position of -73459 and every player then read
                        // as the origin.
                        if (!reliable_transform_position(candidate)) continue;
                        g_transform_layout = {data_offset, index_offset, entries_i * 8,
                                              parents_i * 8, proc::pid};
                        out = candidate;
                        diag::log("INFO", "Unity Transform layout found data=+0x%x index=+0x%x entries=+0x%x parents=+0x%x pos=(%.3f %.3f %.3f)",
                                  data_offset, index_offset, entries_i * 8, parents_i * 8,
                                  out.x, out.y, out.z);
                        return true;
                    }
                }
            }
        }
        diag::log("WARN", "Unity Transform layout probe found no valid hierarchy");
        return false;
    }

    inline Vector4 quaternion_multiply(const Vector4& a, const Vector4& b) noexcept {
        return Vector4(
            a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
    }

    // Resolve a Transform's world-space position using its LOCAL position,
    // then applying each ancestor rotation/scale/translation in child-to-root
    // order. The earlier root-to-child order rotated an already-world-space
    // parent position by the child's local transform and produced wrong bone
    // coordinates when parent transforms were rotated or scaled.
    inline bool world_pos_by_index_live(int index, uint64_t entries,
                                        const int* pars, int pcount,
                                        Vector3& out) noexcept {
        if (!pars || index < 0 || index >= pcount) return false;
        TransformEntry child{};
        if (!mem_read(entries + uint64_t(index) * sizeof(TransformEntry),
                      &child, sizeof(child)) || !entry_valid(child)) return false;
        Vector3 result(child.position.x, child.position.y, child.position.z);
        int parent = pars[index];
        int steps = 0;
        while (parent >= 0) {
            if (parent >= pcount || steps++ >= 128) return false;
            TransformEntry ancestor{};
            if (!mem_read(entries + uint64_t(parent) * sizeof(TransformEntry),
                          &ancestor, sizeof(ancestor)) || !entry_valid(ancestor)) return false;
            Vector4 ancestor_rotation = ancestor.rotation;
            if (!normalize_quaternion(ancestor_rotation)) return false;
            const Vector3 scaled(result.x * ancestor.scale.x,
                                 result.y * ancestor.scale.y,
                                 result.z * ancestor.scale.z);
            result = rotate(ancestor_rotation, scaled) +
                     Vector3(ancestor.position.x, ancestor.position.y, ancestor.position.z);
            const int next = pars[parent];
            if (next == parent) return false;
            parent = next;
        }
        if (parent < -1 || !plausible_world_position(result)) return false;
        out = result;
        return true;
    }

    inline bool normalize_quaternion(Vector4& q) noexcept {
        const float norm = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        if (!std::isfinite(norm) || norm < .25f || norm > 2.f) return false;
        q.x /= norm; q.y /= norm; q.z /= norm; q.w /= norm;
        return true;
    }

    inline bool decode_transform_pose(uint64_t native, Vector3& position, Vector4& rotation) noexcept {
        // A transform layout is scoped to both PID and memory-engine epoch.
        // Reusing a layout across an engine remap could decode unrelated data.
        if (!obj_ptr(native)) return false;
        if (g_transform_layout.pid != proc::pid ||
            g_transform_layout_epoch != memv2::engine().epoch() ||
            g_transform_layout.data_offset < 0 ||
            g_transform_layout.index_offset < 0 ||
            g_transform_layout.entries_offset < 0 ||
            g_transform_layout.parents_offset < 0) {
            if (!native_transform_position(native, position)) return false;
        }
        const auto layout = g_transform_layout;
        if (layout.pid != proc::pid ||
            g_transform_layout_epoch != memv2::engine().epoch() ||
            layout.data_offset < 0 || layout.index_offset < 0 ||
            layout.entries_offset < 0 || layout.parents_offset < 0) return false;
        const uint64_t data = rpm<uint64_t>(native + uint64_t(layout.data_offset));
        const int index = rpm<int>(native + uint64_t(layout.index_offset));
        if (!plausible(data) || index < 0 || index > 8192) return false;
        const uint64_t entries = rpm<uint64_t>(data + uint64_t(layout.entries_offset));
        const uint64_t parents = rpm<uint64_t>(data + uint64_t(layout.parents_offset));
        if (!plausible(entries) || !plausible(parents) || entries == parents) return false;
        TransformEntry current{};
        if (!mem_read(entries + uint64_t(index) * sizeof(TransformEntry), &current, sizeof(current)) ||
            !entry_valid(current)) return false;
        position = Vector3(current.position.x, current.position.y, current.position.z);
        rotation = current.rotation;
        int parent = rpm<int>(parents + uint64_t(index) * sizeof(int));
        int guard = 0;
        while (parent >= 0 && parent <= 8192 && guard++ < 128) {
            TransformEntry entry{};
            if (!mem_read(entries + uint64_t(parent) * sizeof(TransformEntry), &entry, sizeof(entry)) ||
                !entry_valid(entry)) return false;
            Vector4 ancestor_rotation = entry.rotation;
            if (!normalize_quaternion(ancestor_rotation)) return false;
            Vector3 scaled(position.x * entry.scale.x, position.y * entry.scale.y, position.z * entry.scale.z);
            position = rotate(ancestor_rotation, scaled) + Vector3(entry.position.x, entry.position.y, entry.position.z);
            rotation = quaternion_multiply(ancestor_rotation, rotation);
            const int next = rpm<int>(parents + uint64_t(parent) * sizeof(int));
            if (next == parent) return false;
            parent = next;
        }
        if (guard >= 128 || parent < -1 || !plausible_world_position(position)) return false;
        // The old implementation divided by 'norm' twice. That left the
        // reported world quaternion non-unit (norm = 1 / original_norm),
        // distorting forward vectors, ray errors and camera fallback poses.
        return normalize_quaternion(rotation);
    }

    inline matrix view_from_pose(const Vector3& position, const Vector4& rotation) noexcept {
        const Vector3 right = rotate(rotation, Vector3(1.f, 0.f, 0.f));
        const Vector3 up = rotate(rotation, Vector3(0.f, 1.f, 0.f));
        const Vector3 forward = rotate(rotation, Vector3(0.f, 0.f, 1.f));
        matrix view{};
        float* m = reinterpret_cast<float*>(&view);
        m[0] = right.x;    m[4] = right.y;    m[8] = right.z;
        m[1] = up.x;       m[5] = up.y;       m[9] = up.z;
        m[2] = -forward.x; m[6] = -forward.y; m[10] = -forward.z;
        m[12] = -(right.x * position.x + right.y * position.y + right.z * position.z);
        m[13] = -(up.x * position.x + up.y * position.y + up.z * position.z);
        m[14] = forward.x * position.x + forward.y * position.y + forward.z * position.z;
        m[15] = 1.f;
        return view;
    }

    inline matrix perspective(float vertical_fov_degrees, float aspect) noexcept {
        matrix projection{};
        float* p = reinterpret_cast<float*>(&projection);
        const float near_plane = .03f, far_plane = 1000.f;
        const float f = 1.f / std::tan(vertical_fov_degrees * 0.00872664626f);
        p[0] = f / std::max(aspect, .1f);
        p[5] = f;
        p[10] = -(far_plane + near_plane) / (far_plane - near_plane);
        p[11] = -1.f;
        p[14] = -(2.f * far_plane * near_plane) / (far_plane - near_plane);
        return projection;
    }

    inline uint64_t find_part(uint64_t player, uint64_t part_class) noexcept {
        const uint64_t container = rpm<uint64_t>(player + v100::player_parts);
        const uint64_t list = rpm<uint64_t>(container + v100::parts_list);
        const int count = rpm<int>(list + v100::list_count);
        const uint64_t array = rpm<uint64_t>(list + v100::list_items);
        const uint64_t length = rpm<uint64_t>(array + v100::array_length);
        if (!part_class || !plausible(container) || !plausible(list) || !plausible(array) ||
            count <= 0 || count > 64 || length < uint64_t(count) || length > 256) return 0;
        for (int i = 0; i < count; ++i) {
            const uint64_t part = rpm<uint64_t>(array + v100::array_data + uint64_t(i) * 8);
            if (exact_class(part, part_class)) return part;
        }
        return 0;
    }

    // Weapon ESP: conservative read-only lookup. The external 1.1.0 profile
    // supplies part/instance slots and the equipped-weapon ID offset. Return
    // unavailable when ANY link cannot be validated: never invent an ID.
    // This reads the player's weapon collection, not the weapon in hand.
    // Unknown is distinct from absent so a transient read failure cannot
    // incorrectly identify a bomb as dropped.
    inline bomb_inventory::State bomb_in_inventory(uint64_t actor) noexcept {
        if (!plausible(actor)) return bomb_inventory::State::Unknown;
        const uint64_t part_class = class_at(v100::weapon_part_typeinfo);
        const uint64_t inventory_class = class_at(0xCD361C8); // yhn
        const uint64_t weapon_class = class_at(v100::weapon_instance_typeinfo); // jrx
        if (!part_class || !weapon_class) return bomb_inventory::State::Unknown;
        const uint64_t part = find_part(actor, part_class);
        if (!plausible(part)) return bomb_inventory::State::Unknown;
        const auto read_ptr = [](uint64_t address) { return rpm<uint64_t>(address); };
        const auto read_int = [](uint64_t address) { return rpm<int32_t>(address); };
        const auto same_class = [](uint64_t obj, uint64_t klass) { return exact_class(obj, klass); };
        const auto is_bomb = [](int weapon_id) -> int {
            const char* name = weapon_names::lookup(weapon_id);
            return !name ? -1 : (std::strcmp(name, "Bomb") == 0 ? 1 : 0);
        };
        const auto stashed = bomb_inventory::inspect(part, inventory_class, weapon_class,
            read_ptr, read_int, same_class, is_bomb);
        // Some loadouts keep bomb-bearing jrx instances in the alternate
        // slot collection instead of yhn. Probe both conservatively.
        const uint64_t slots_class = class_at(0xCD34DC8); // vch
        const auto slots = bomb_inventory::inspect_secondary(part, slots_class,
            weapon_class, read_ptr, read_int, same_class, is_bomb);
        const auto result = bomb_inventory::combine(stashed, slots);
        static long long last_source_log = 0;
        if (diag::every(last_source_log, 15000)) {
            auto status_name = [](bomb_inventory::State state) -> const char* {
                return state == bomb_inventory::State::Present ? "present" :
                       state == bomb_inventory::State::Absent ? "absent" : "unknown";
            };
            diag::log("BOMBER", "sources yhn=%s vch=%s combined=%s",
                status_name(stashed), status_name(slots), status_name(result));
        }
        return result;
    }

    inline int equipped_weapon_id(uint64_t player) noexcept {
        if (!plausible(player)) return -1;
        const uint64_t part_class = class_at(v100::weapon_part_typeinfo);
        const uint64_t instance_class = class_at(v100::weapon_instance_typeinfo);
        if (!part_class || !instance_class) return -1;
        const uint64_t part = find_part(player, part_class);
        if (!plausible(part)) return -1;
        const uint64_t instance = rpm<uint64_t>(part + v100::nrk_active_weapon);
        if (!plausible(instance) || !exact_class(instance, instance_class)) return -1;
        // An ID is a small integer, not a pointer or the low bits of one.
        const uint32_t id = rpm<uint32_t>(instance + v100::qjf_weapon_id);
        return (id >= 1 && id <= 4095) ? static_cast<int>(id) : -1;
    }

    inline std::vector<camera_candidate> camera_fallback_candidates(
        uint64_t local_player, int pivot, float eye_height,
        int rotation_source, float fov, float aspect) {
        std::vector<camera_candidate> result;
        const uint64_t ios_class = class_at(v100::aim_component_typeinfo);
        const uint64_t controller = find_player_component(local_player, ios_class);
        // Matched dump: yjp.zmyf +0x38 -> kgd. Verify the referenced class
        // before reading its +0x10 full and +0x20 yaw-only quaternions.
        const uint64_t state_candidate = controller ?
            rpm<uint64_t>(controller + aim_dump110::kAimComponentRotations) : 0;
        const uint64_t rotation_class = class_at(aim_dump110::kRotationClassTypeInfo);
        const uint64_t aim_state = obj_ptr(state_candidate) &&
            plausible(rotation_class) && exact_class(state_candidate, rotation_class) ?
            state_candidate : 0;
        Vector4 view_rotation = aim_state ?
            rpm<Vector4>(aim_state + aim_dump110::kRotationView) : Vector4{};
        Vector4 yaw = aim_state ?
            rpm<Vector4>(aim_state + aim_dump110::kRotationYaw) : Vector4{};
        const bool view_rotation_valid = normalize_quaternion(view_rotation);
        const bool yaw_valid = normalize_quaternion(yaw);
        Vector4 state_rotation{};
        const bool state_rotation_valid = view_rotation_valid;
        if (view_rotation_valid) state_rotation = view_rotation;
        // The 1.1.0 dump defines nrk+0x48 as an int (graffiti component),
        // not a weapon Transform. The old nrk camera fallback is removed.
        uint64_t selected_offset = 0;
        float forward_y = 0.f;
        // These transforms still provide the stable view origin. Their world
        // rotation is replaced by the live hit-transform rotation when valid.
        const uint64_t first_pivot = pivot == 1 ? aim_dump110::kAimPivotFirst : aim_dump110::kAimPivotSecond;
        const uint64_t second_pivot = pivot == 1 ? aim_dump110::kAimPivotSecond : aim_dump110::kAimPivotFirst;
        for (uint64_t offset : {first_pivot, second_pivot}) {
            const uint64_t managed = rpm<uint64_t>(controller + offset);
            const uint64_t native = obj_ptr(managed) ?
                rpm<uint64_t>(managed + v100::unity_cached_ptr) : 0;
            Vector3 position{}; Vector4 transform_rotation{};
            if (!native || !decode_transform_pose(native, position, transform_rotation)) continue;
            // The pivot sits at the character root; the rendered camera is at
            // eye level. Adjustable because the exact height is unverified.
            position.y += eye_height;

            // Which rotation matches the RENDERED camera during recoil is the
            // open question. The aim state is the input the player controls;
            // the recoil kick is applied on top of it by the game, so these
            // two diverge exactly while shooting - which is when the boxes
            // come off the bodies.
            Vector4 rotation = transform_rotation;
            switch (rotation_source) {
                case 1: break;                                            // transform's own
                case 2: // Legacy weapon source unavailable: use verified kgd.
                default:
                    if (state_rotation_valid) rotation = state_rotation;
                    break;
            }

            // Pitch from each candidate source, so one log taken while firing
            // shows which one carries the recoil kick.
            static thread_local long long pitch_log = 0;
            if (diag::every(pitch_log, 2000)) {
                auto pitch_deg = [](const Vector4& q) {
                    const Vector3 f = rotate(q, Vector3(0.f, 0.f, 1.f));
                    return std::asin(std::max(-1.f, std::min(1.f, -f.y))) * 57.2957795f;
                };
                diag::log("PITCH", "transform=%.2f view=%.2f%s "
                          "weapon_source=blocked_dump_mismatch using=%d -> %.2f deg",
                          pitch_deg(transform_rotation),
                          state_rotation_valid ? pitch_deg(state_rotation) : 0.f,
                          state_rotation_valid ? "" : "(invalid)",
                          rotation_source, pitch_deg(rotation));
            }

            forward_y = rotate(rotation, Vector3(0.f, 0.f, 1.f)).y;
            result.push_back({native, view_from_pose(position, rotation),
                              perspective(fov, aspect)});
            selected_offset = offset;
            break;
        }
        static thread_local long long fallback_log = 0;
        if (diag::every(fallback_log, 5000))
            diag::log("CAMERA", "transform fallback controller=0x%llx generated=%zu origin=yjp+0x%llx rotation=%s state=0x%llx viewQ=(%.3f %.3f %.3f %.3f) yawQ=(%.3f %.3f %.3f %.3f valid=%d) forwardY=%.3f fov=60 aspect=%.3f",
                      (unsigned long long)controller, result.size(),
                      (unsigned long long)selected_offset,
                      state_rotation_valid ? "kgd:view(+0x10)" : "yjp:Transform",
                      (unsigned long long)aim_state, view_rotation.x, view_rotation.y,
                      view_rotation.z, view_rotation.w, yaw.x, yaw.y, yaw.z, yaw.w,
                      yaw_valid ? 1 : 0,
                      forward_y, aspect);
        return result;
    }

    inline void dump_memory(const char* label, uint64_t address, size_t bytes) {
        if (!address || bytes == 0 || bytes > 0x200) return;
        unsigned char buffer[0x200]{};
        if (!mem_read(address, buffer, bytes)) {
            diag::log("DEEP", "%s address=0x%llx bytes=0x%zx unreadable", label,
                      (unsigned long long)address, bytes);
            return;
        }
        diag::log("DEEP", "%s address=0x%llx bytes=0x%zx", label,
                  (unsigned long long)address, bytes);
        for (size_t offset = 0; offset + 16 <= bytes; offset += 16) {
            uint64_t q0 = 0, q1 = 0;
            float f[4]{};
            std::memcpy(&q0, buffer + offset, 8);
            std::memcpy(&q1, buffer + offset + 8, 8);
            std::memcpy(f, buffer + offset, 16);
            diag::log("DEEP", "%s+0x%03zx q=%016llx %016llx f=(%g %g %g %g)", label,
                      offset, (unsigned long long)q0, (unsigned long long)q1,
                      f[0], f[1], f[2], f[3]);
        }
    }

    inline void dump_code(const char* label, uint64_t address) {
        uint32_t words[16]{};
        if (!mem_read(address, words, sizeof(words))) return;
        diag::log("CODE", "%s address=0x%llx", label, (unsigned long long)address);
        for (int i = 0; i < 16; i += 4)
            diag::log("CODE", "+0x%02x %08x %08x %08x %08x", i * 4,
                      words[i], words[i + 1], words[i + 2], words[i + 3]);
    }

    inline void deep_transform_diagnostics(uint64_t player, const std::vector<uint64_t>& candidates) {
        diag::log("DEEP", "begin player=0x%llx libunity=0x%llx candidates=%zu",
                  (unsigned long long)player, (unsigned long long)proc::lib, candidates.size());
        dump_code("ake::xdzx", proc::lib + 0x9489018);
        dump_code("Transform::get_position", proc::lib + 0x67EF458);
        dump_code("Transform::get_position_Injected", proc::lib + 0x67EF4E8);
        dump_code("Transform::GetPositionAndRotation(native)", proc::lib + 0x53764E0);
        dump_memory("player", player, 0xB0);

        uint64_t float3_array = rpm<uint64_t>(player + 0x60);
        uint64_t float3_length = rpm<uint64_t>(float3_array + v100::array_length);
        diag::log("DEEP", "player+0x60 float3Array=0x%llx length=%llu interface68=0x%llx",
                  (unsigned long long)float3_array, (unsigned long long)float3_length,
                  (unsigned long long)rpm<uint64_t>(player + 0x68));
        if (float3_array && float3_length > 0 && float3_length <= 64)
            dump_memory("player.float3[]", float3_array + v100::array_data,
                        std::min<size_t>(size_t(float3_length) * 12, 0xC0));

        for (size_t i = 0; i < candidates.size(); ++i) {
            char managed_label[32], native_label[32], pointer_label[40];
            std::snprintf(managed_label, sizeof(managed_label), "managed[%zu]", i);
            std::snprintf(native_label, sizeof(native_label), "native[%zu]", i);
            dump_memory(managed_label, candidates[i], 0x60);
            uint64_t native = rpm<uint64_t>(candidates[i] + v100::unity_cached_ptr);
            dump_memory(native_label, native, 0x100);
            uint64_t words[32]{};
            if (!native || !mem_read(native, words, sizeof(words))) continue;
            int dumped = 0;
            for (size_t word = 0; word < 32 && dumped < 8; ++word) {
                uint64_t pointer = words[word];
                if (!plausible(pointer) || (pointer >= native && pointer < native + 0x200)) continue;
                bool duplicate = false;
                for (size_t previous = 0; previous < word; ++previous)
                    if (words[previous] == pointer) duplicate = true;
                if (duplicate) continue;
                std::snprintf(pointer_label, sizeof(pointer_label), "native[%zu].ptr+0x%zx", i, word * 8);
                dump_memory(pointer_label, pointer, 0x40);
                ++dumped;
            }
        }
        diag::log("DEEP", "end player=0x%llx", (unsigned long long)player);
    }

    inline std::vector<uint64_t> transform_candidates(uint64_t p) {
        std::vector<uint64_t> result;
        uint64_t transforms_class = class_at(v100::transforms_typeinfo);
        uint64_t model_class = class_at(v100::model_typeinfo);
        uint64_t container = rpm<uint64_t>(p + v100::player_parts);
        uint64_t list = rpm<uint64_t>(container + v100::parts_list);
        int count = rpm<int>(list + v100::list_count);
        uint64_t array = rpm<uint64_t>(list + v100::list_items);
        uint64_t length = rpm<uint64_t>(array + v100::array_length);
        if (!transforms_class || !container || !list || !array || count <= 0 || count > 64 || length < uint64_t(count) || length > 256) return result;
        for (int i = 0; i < count; ++i) {
            uint64_t part = rpm<uint64_t>(array + v100::array_data + uint64_t(i) * 8);
            if (exact_class(part, transforms_class)) {
                uint64_t a = rpm<uint64_t>(part + v100::transform_a);
                uint64_t b = rpm<uint64_t>(part + v100::transform_b);
                if (a) result.push_back(a);
                if (b && b != a) result.push_back(b);
            } else if (model_class && exact_class(part, model_class)) {
                uint64_t transform = rpm<uint64_t>(part + v100::model_transform);
                if (transform) result.push_back(transform);
            }
        }
        return result;
    }

    // transform_candidates() walks the whole parts list and class-checks every
    // entry: on a full lobby that is a few hundred process_vm_readv calls per
    // player, per call, and position() is called several times a frame. The
    // part list only changes on spawn/respawn, so the resolved transforms are
    // cached and the per-frame cost drops to the pose decode itself.
    struct transform_cache_entry {
        uint32_t id = 0;
        long long refreshed = 0;
        long long id_checked_ms = 0;
        std::vector<uint64_t> transforms;
    };
    inline thread_local std::unordered_map<uint64_t, transform_cache_entry> g_transform_cache;
    inline thread_local int g_transform_cache_pid = -1;
    inline thread_local uint64_t g_transform_cache_lib = 0;
    inline thread_local uint64_t g_transform_cache_epoch = 0;

    inline const std::vector<uint64_t>& cached_transform_candidates(uint64_t p, bool force = false) {
        if (g_transform_cache_pid != proc::pid || g_transform_cache_lib != proc::lib ||
            g_transform_cache_epoch != memv2::engine().epoch()) {
            g_transform_cache.clear();
            g_transform_cache_pid = proc::pid;
            g_transform_cache_lib = proc::lib;
            g_transform_cache_epoch = memv2::engine().epoch();
        }
        if (g_transform_cache.size() > 128) g_transform_cache.clear();
        transform_cache_entry& entry = g_transform_cache[p];
        const long long now = diag::now_ms();
        // Network identity changes on respawn, not at 60 Hz. Keep visual
        // transform decoding at 60 Hz while checking identity every 200 ms.
        if (force || !entry.id_checked_ms || now - entry.id_checked_ms >= 200) {
            const uint32_t id = rpm<uint32_t>(p + v100::net_object_id);
            entry.id_checked_ms = now;
            if (entry.id != id) {
                entry.id = id;
                entry.transforms.clear();
            }
        }
        if (force || entry.transforms.empty() || now - entry.refreshed > 2500) {
            entry.refreshed = now;
            entry.transforms = transform_candidates(p);
        }
        return entry.transforms;
    }

    inline void forget_transforms(uint64_t p) { g_transform_cache.erase(p); }


    // Cheap refresh using previously verified transforms only. A cache miss,
    // invalid hierarchy or remap returns no sample; a later discovery pass
    // performs the costly rebuilding away from the 25ms live refresh path.
    inline Vector3 position_fast(uint64_t p) noexcept {
        // An Android PID can survive a Unity remap. Never dereference cache
        // entries discovered against a different process/library generation.
        if (g_transform_cache_pid != proc::pid || g_transform_cache_lib != proc::lib ||
            g_transform_cache_epoch != memv2::engine().epoch())
            return {};
        const auto it = g_transform_cache.find(p);
        if (it == g_transform_cache.end() || it->second.transforms.empty() ||
            it->second.id == 0 || it->second.id_checked_ms == 0) return {};
        for (uint64_t transform : it->second.transforms) {
            const uint64_t native = rpm<uint64_t>(transform + v100::unity_cached_ptr);
            Vector3 pos{};
            if (native && native_transform_position(native, pos, false) &&
                (std::fabs(pos.x) > .001f || std::fabs(pos.y) > .001f ||
                 std::fabs(pos.z) > .001f)) return pos;
        }
        return {};
    }

    inline Vector3 position(uint64_t p) noexcept {
        Vector3 zero_fallback{};
        bool decoded = false;
        // Second pass with force=true: a respawn swaps the part objects, and a
        // cached list that no longer decodes must not freeze the body in place.
        for (int attempt = 0; attempt < 2 && !decoded; ++attempt) {
            const std::vector<uint64_t>& candidates = cached_transform_candidates(p, attempt == 1);
            for (uint64_t transform : candidates) {
                uint64_t native = rpm<uint64_t>(transform + v100::unity_cached_ptr);
                Vector3 result{};
                if (native && native_transform_position(native, result)) {
                    decoded = true;
                    zero_fallback = result;
                    if (std::fabs(result.x) > .001f || std::fabs(result.y) > .001f || std::fabs(result.z) > .001f)
                        return result;
                }
            }
        }
        const std::vector<uint64_t>& candidates = g_transform_cache[p].transforms;
        static long long last = 0;
        if (rpm<uint8_t>(p + v100::player_local) != 0 && diag::every(last, 5000)) {
            diag::log("TRANSFORM", "player=0x%llx managedCandidates=%zu decoded=%d allZero=%d",
                      (unsigned long long)p, candidates.size(), decoded ? 1 : 0, decoded ? 1 : 0);
            for (size_t i = 0; i < candidates.size(); ++i) {
                uint64_t native = rpm<uint64_t>(candidates[i] + v100::unity_cached_ptr);
                diag::log("TRANSFORM", "candidate[%zu] managed=0x%llx native=0x%llx data38=0x%llx index40=%d",
                          i, (unsigned long long)candidates[i], (unsigned long long)native,
                          (unsigned long long)rpm<uint64_t>(native + 0x38), rpm<int>(native + 0x40));
            }
#if defined(AL_ENABLE_TRANSFORM_DEEP_DIAGNOSTICS)
            // Full remote hierarchy dumps are intentionally opt-in: they
            // issue many reads and must not run in the normal overlay path.
            deep_transform_diagnostics(p, candidates);
#endif
        }
        return decoded ? zero_fallback : Vector3{};
    }

    inline bool local(uint64_t p) noexcept { return rpm<uint8_t>(p + v100::player_local) != 0; }
    inline int team(uint64_t p) noexcept { return int(rpm<uint8_t>(p + v100::player_team)); }

    inline bool health_sample(uint64_t p, int& out) noexcept {
        out = 0;
        static thread_local int class_pid = -1;
        static thread_local uint64_t class_lib = 0, stats_class = 0;
        static thread_local long long last_class_probe = 0;
        const long long now = diag::now_ms();
        if (class_pid != proc::pid || class_lib != proc::lib) {
            class_pid = proc::pid;
            class_lib = proc::lib;
            stats_class = 0;
            last_class_probe = 0;
        }
        if (!stats_class && (!last_class_probe || now - last_class_probe >= 1000)) {
            last_class_probe = now;
            stats_class = class_at(v100::stats_typeinfo);
        }
        if (!stats_class || !p) return false;
        const uint64_t stats = rpm<uint64_t>(p + v100::player_stats);
        if (!exact_class(stats, stats_class)) return false;
        static_assert(v100::stats_max_hp == v100::stats_hp + 4,
                      "HP and max HP should be read in one remote syscall");
        uint16_t values[3]{};
        if (!mem_read(stats + v100::stats_hp, values, sizeof(values))) return false;
        const uint16_t hp = values[0], max_hp = values[2];
        if (!max_hp || max_hp > 10000 || hp > max_hp) return false;
        out = static_cast<int>(hp);
        return true;
    }

    inline int health(uint64_t p) noexcept {
        int hp = 0;
        return health_sample(p, hp) ? hp : 0;
    }
}
