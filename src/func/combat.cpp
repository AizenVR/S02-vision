// VibeHack external aim calculation and screen-space target selection.
// Game memory access stays within the existing Vision 1.1.0 adapter.
#include "combat.hpp"
#include "../ui/theme/theme.hpp"
#include "visuals.hpp"
#include "vibehack_aim_core.hpp"
#include "aim_multi_bone.hpp"
#include "aim_simple_controls.hpp"
#include "aim_worker.hpp"
#include "aim_visibility_priority.hpp"
#include "../game/math.hpp"
#include "aim_fire_check.hpp"
#include "../game/aim_visibility.hpp"
#include "../game/native_awall.hpp"
#include "../game/native_awall_refresh_policy.hpp"
#include "../game/map_detection.hpp"
#include "aim_transform_writer.hpp"
#include "curtis_axis_writer.hpp"
#include "../game/aim_dump_profile_110.hpp"
#include "../game/game.hpp"
#include "../game/player.hpp"
#include "../other/diag.hpp"
#include "../other/memory.hpp"
#include "../ui/bar.hpp"
#include "../ui/cfg.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
static_assert(aim_dump110::kAimComponentRotations == 0x38 &&
              aim_dump110::kRotationView == 0x10 &&
              aim_dump110::kRotationYaw == 0x20,
              "The Vision adapter needs matching build-specific rotation fields");
struct RotationPair { Vector4 view{}, yaw{}; };
static_assert(sizeof(RotationPair) == 32, "Two Unity quaternions occupy 32 bytes");

std::atomic<const char*> work_stage{"idle"};
char state_label[160] = "Disabled";
int session_pid = -1;
std::uint64_t session_lib = 0, session_local = 0, session_epoch = 0;
std::uint32_t session_net_id = 0, locked_id = 0;
long long last_aim_log = 0, last_pivot_log = 0, last_write_log = 0;
long long last_fire_log = 0, last_visible_log = 0, last_aim_idle_log = 0;
combat::InputContext input_context{};
vibehack_aim::FrameState frame_state{};
aim_fire_check::State fire_state{};
bool independent_worker_live = false;

struct StageGuard {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const char* current = "start";
    void set(const char* value) noexcept {
        current = value;
        work_stage.store(value, std::memory_order_release);
    }
    ~StageGuard() {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (ms > 40) {
            static long long last_slow_log = 0;
            if (diag::every(last_slow_log, 2000))
                diag::log("AIMPERF", "elapsed_ms=%lld stage=%s",
                          static_cast<long long>(ms), current);
        }
        work_stage.store("idle", std::memory_order_release);
    }
};
void set_status(const char* msg) {
    std::snprintf(state_label, sizeof(state_label), "%s", msg);
}
Vector3 camera_eye(const matrix& m) {
    return {-(m.m11 * m.m41 + m.m12 * m.m42 + m.m13 * m.m43),
            -(m.m21 * m.m41 + m.m22 * m.m42 + m.m23 * m.m43),
            -(m.m31 * m.m41 + m.m32 * m.m42 + m.m33 * m.m43)};
}
vibehack_aim::Vec3 nvec(const Vector3& v) { return {v.x, v.y, v.z}; }
bool read_view(const matrix& view, vibehack_aim::Vec3& eye,
               vibehack_aim::Vec3& forward) {
    eye = nvec(camera_eye(view));
    forward = {-view.m13, -view.m23, -view.m33};
    return vibehack_aim::finite(eye) && vibehack_aim::normalize(forward);
}
struct Selection {
    vibehack_aim::Candidate target{};
    std::vector<vibehack_aim::Candidate> pool;
    bool present = false;
    unsigned clear = 0, blocked = 0, unknown = 0, rays = 0;
    unsigned invalid = 0, team = 0, no_bone = 0, no_projection = 0, outside_fov = 0;
};
struct VisibilitySession {
    map_detection::detector scene;
    int pid = -1;
    std::uint64_t base = 0, world = 0, epoch = 0;
    long long last_scene_probe = 0;
    unsigned missing_scene_samples = 0;
};
VisibilitySession visibility_session{};

bool nex_known_scene(const std::string& name) {
    // Names supported by the existing live scene reader, including the
    // canonical alias TrainingOutside -> training.
    static constexpr const char* names[] = {
        "arena", "block", "breeze", "bridge", "cableway", "dune",
        "favelas", "hanami", "hanari", "perimeter", "pipeline",
        "polygon", "pool", "prison", "province", "pyramid", "rust",
        "sandstone", "sandyards", "temple", "training", "village",
        "yard", "zone7", "calypso", "lakeside"
    };
    const auto candidate = map_detection::canonical(name);
    for (const char* map : names)
        if (candidate == map) return true;
    return false;
}

void update_live_visibility(bool enabled, std::uint64_t local) {
    auto& state = visibility_session;
    if (!enabled || !obj_ptr(local) || proc::pid <= 0 || !proc::lib) {
        native_awall::pause();
        state = {};
        return;
    }
    const std::uint64_t world = rpm<std::uint64_t>(local + v100::player_world);
    const std::uint64_t epoch = memv2::engine().epoch();
    if (!obj_ptr(world)) {
        native_awall::pause();
        state = {};
        return;
    }
    if (state.pid != proc::pid || state.base != proc::lib ||
        state.world != world || state.epoch != epoch) {
        native_awall::pause();
        state = {};
        state.pid = proc::pid;
        state.base = proc::lib;
        state.world = world;
        state.epoch = epoch;
    }
    const long long now = diag::now_ms();
    const long long scene_interval = state.scene.ready
        ? native_awall_refresh_policy::kSceneProbeMs : 600;
    if (!state.last_scene_probe || now - state.last_scene_probe >= scene_interval) {
        state.last_scene_probe = now;
        map_detection::scene_snapshot snapshot{};
        const bool valid = map_detection::read_map_scene(proc::lib,
            [](std::uint64_t a, void* b, std::size_t n) { return mem_read(a,b,n); },
            [](const std::string& name) { return nex_known_scene(name); },
            snapshot);
        // One transient read failure during round transitions should not
        // repeatedly tear down a verified geometry snapshot.
        if (valid && nex_known_scene(snapshot.name)) {
            state.missing_scene_samples = 0;
            state.scene.observe(snapshot, true);
        } else if (++state.missing_scene_samples >= 3) {
            state.scene.observe({}, false);
        }
    }
    if (!state.scene.ready) {
        native_awall::pause();
        return;
    }
    native_awall::tick(true, {proc::pid, proc::lib, world, state.scene.current,
                              epoch, false});
}

bool trace_sight(std::uint64_t world, vibehack_aim::Vec3 eye,
                 vibehack_aim::Vec3 target) {
    if (!native_awall::ready(world)) return false;
    return aim_visibility::direct_clear(
        Vector3(eye.x, eye.y, eye.z), Vector3(target.x, target.y, target.z),
        [world](const Vector3& origin, const Vector3& direction, float length) {
            return native_awall::closest(world, origin, direction, length);
        });
}

Selection choose_target(uint64_t local, vibehack_aim::Vec3 eye,
                        vibehack_aim::Vec3 forward, std::uint32_t locked_id) {
    Selection output{};
    (void)forward;
    const int local_team = player::team(local);
    if (local_team != 1 && local_team != 2) return output;
    const float radius_px = vibehack_aim::fov_radius_pixels(
        std::clamp(cfg::aim::fov, 1.f, 85.f), g_sh,
        std::fabs(visuals::proj_matrix().m22));
    if (radius_px <= 0.f || g_sw <= 0.f || g_sh <= 0.f) return output;
    const vibehack_aim::TargetMode mode{
        std::clamp(cfg::aim::target_mode, 0, 2), radius_px,
        std::clamp(cfg::aim::max_dist, 1.f, 600.f)};
    const int bone_mask = aim_multi_bone::sanitize(cfg::aim::bone_mask);
    const long long now = diag::now_ms();
    const std::uint64_t world = visibility_session.world;
    const bool require_los = cfg::aim::visible_check;
    std::vector<vibehack_aim::Candidate> eligible;
    eligible.reserve(visuals::aim_candidates().size());

    for (const auto& enemy : visuals::aim_candidates()) {
        if (!obj_ptr(enemy.object) || enemy.object == local || !enemy.net_id ||
            enemy.health <= 0 || !std::isfinite(enemy.distance) ||
            enemy.distance < 0.f || enemy.distance > mode.max_distance ||
            enemy.sampled_at_ms <= 0 || now < enemy.sampled_at_ms ||
            now - enemy.sampled_at_ms > 350) { ++output.invalid; continue; }
        const int team = player::team(enemy.object);
        if ((team != 1 && team != 2) || team == local_team) {
            ++output.team;
            continue;
        }

        // Multiple selected regions are independent input candidates, but
        // produce just one result per enemy. This preserves sticky net_id and
        // prevents a multi-select mask from biasing global target priority.
        vibehack_aim::Candidate best_candidate{};
        aim_multi_bone::Pick best_pick{};
        bool had_bone = false, had_projection = false;
        for (int index = 0; index < aim_multi_bone::kCount; ++index) {
            if (!aim_multi_bone::selected(bone_mask, index)) continue;
            const int bone = vibehack_aim::bone_id(index);
            if (bone < 0) continue;
            Vector3 position{};
            const bool exact = visuals::rig_bone(enemy, bone, position);
            if (!exact) {
                if (cfg::aim::require_bone) continue;
                // Approximate only central torso points. Limbs require real
                // verified bone samples; a generic vertical offset would
                // point at an unrelated location.
                float height = -1.f;
                if (bone == 10) height = 1.67f;
                else if (bone == 9) height = 1.52f;
                else if (bone == 8) height = 1.3f;
                else if (bone == 0) height = .5f;
                if (height < 0.f) continue;
                position = enemy.position;
                position.y += height;
            }
            had_bone = true;
            vibehack_aim::Candidate candidate{};
            candidate.object = enemy.object;
            candidate.id = enemy.net_id;
            candidate.position = nvec(position);
            candidate.distance = enemy.distance;
            candidate.health = enemy.health;
            candidate.precise = exact;
            ImVec2 screen{};
            if (!world_to_screen(position, visuals::view_matrix(),
                                 visuals::proj_matrix(), screen) ||
                !vibehack_aim::screen_error(screen.x, screen.y, g_sw, g_sh,
                                           candidate.screen_error_px)) continue;
            had_projection = true;
            if (!vibehack_aim::valid(candidate, mode)) continue;
            const aim_multi_bone::Pick pick{index,candidate.screen_error_px,exact};
            if (aim_multi_bone::preferable(pick,best_pick)) {
                best_pick = pick;
                best_candidate = candidate;
            }
        }
        if (best_pick.index >= 0) eligible.push_back(best_candidate);
        else if (!had_bone) ++output.no_bone;
        else if (!had_projection) ++output.no_projection;
        else ++output.outside_fov;
    }
    if (require_los) {
        auto result = aim_visibility_priority::select(
            eligible, mode, native_awall::ready(world),
            [world, eye](const vibehack_aim::Candidate& candidate) {
                return trace_sight(world, eye, candidate.position);
            }, cfg::aim::sticky_target ? locked_id : 0);
        output.target = result.target;
        output.present = result.present;
        output.clear = result.clear;
        output.blocked = result.blocked;
        output.unknown = result.unknown;
        output.rays = result.rays;
        if (result.present) output.pool.push_back(result.target);
    } else {
        output.pool = std::move(eligible);
        output.present = !output.pool.empty();
    }
    return output;
}

// Read the fields consumed by AmmoComponent.qfdp in the matched IL2CPP build.
// uyg lives in mfc.partsContainer (rct::List<eur>), NOT the Unity component
// array at mfc+0x20. A missing part must not silently turn fire check off.
// The equipped-weapon pointer and its id are rechecked across the snapshot.
bool read_ammo_snapshot(std::uint64_t local, std::uint32_t network_id,
                        std::uint64_t epoch, aim_fire_check::Observation& snapshot,
                        const char*& detail) {
    static_assert(v100::qjf_magazine_ammo == 0x52 &&
                  v100::qjf_reserve_ammo == v100::qjf_magazine_ammo + 2,
                  "AmmoComponent.qfdp requires the matched jrx layout");
    const std::uint64_t part_class = class_at(v100::weapon_part_typeinfo);
    const std::uint64_t weapon_class = class_at(v100::weapon_instance_typeinfo);
    if (!obj_ptr(part_class) || !obj_ptr(weapon_class)) {
        detail = "weapon_class_missing"; return false;
    }
    const std::uint64_t part = player::find_part(local, part_class);
    if (!obj_ptr(part) || !exact_class(part, part_class)) {
        detail = "weapon_part_missing"; return false;
    }
    std::uint64_t first_weapon = 0, second_weapon = 0;
    if (!mem_read(part + v100::nrk_active_weapon, &first_weapon, sizeof(first_weapon)) ||
        !obj_ptr(first_weapon) || !exact_class(first_weapon, weapon_class)) {
        detail = "active_weapon_missing"; return false;
    }
    std::uint32_t first_id = 0, second_id = 0;
    // These fields are contiguous on little-endian Android ARM64. Reading a
    // single 4-byte snapshot avoids rejecting a shot merely because the ammo
    // count changed between two separate magazine reads.
    std::uint8_t ammo_fields[4]{};
    if (!mem_read(first_weapon + v100::qjf_weapon_id, &first_id, sizeof(first_id)) ||
        !mem_read(first_weapon + v100::qjf_magazine_ammo, ammo_fields, sizeof(ammo_fields)) ||
        !mem_read(part + v100::nrk_active_weapon, &second_weapon, sizeof(second_weapon)) ||
        !mem_read(first_weapon + v100::qjf_weapon_id, &second_id, sizeof(second_id)) ||
        first_weapon != second_weapon || first_id != second_id ||
        first_id < 1 || first_id > 4095 ||
        !exact_class(part, part_class) || !exact_class(first_weapon, weapon_class)) {
        detail = "weapon_snapshot_changed"; return false;
    }
    const std::uint16_t reserve = static_cast<std::uint16_t>(ammo_fields[2]) |
                                  (static_cast<std::uint16_t>(ammo_fields[3]) << 8);
    snapshot.identity = {proc::pid, proc::lib, epoch, local, network_id,
                         first_weapon, first_id};
    snapshot.magazine = ammo_fields[0];
    snapshot.reserve = reserve;
    detail = "ok";
    return true;
}

bool valid_rotation(const RotationPair& value) {
    Vector4 a = value.view, b = value.yaw;
    return player::normalize_quaternion(a) && player::normalize_quaternion(b);
}

// Read the same kgd rotation state that the verified VISION writer uses.
// Curtis' input-feedback loop must never use a stale render camera as its
// current angle when the actual AimingData is available.
bool read_kgd_angles(uint64_t local,vibehack_aim::Angles& out) {
    out={};
    const uint64_t cls=class_at(v100::aim_component_typeinfo);
    const uint64_t comp=cls?find_player_component(local,cls):0;
    const uint64_t state=comp?rpm<uint64_t>(comp+aim_dump110::kAimComponentRotations):0;
    const uint64_t expected=class_at(aim_dump110::kRotationClassTypeInfo);
    if(!obj_ptr(state)||!plausible(expected)||!exact_class(state,expected))return false;
    RotationPair pair{};
    if(!mem_read(state+aim_dump110::kRotationView,&pair,sizeof(pair))||
       !valid_rotation(pair))return false;
    if (std::fabs(pair.yaw.x)>.01f||std::fabs(pair.yaw.z)>.01f) return false;
    if (pair.view.w<0.f) { pair.view.x=-pair.view.x;pair.view.w=-pair.view.w; }
    if (pair.yaw.w<0.f) { pair.yaw.y=-pair.yaw.y;pair.yaw.w=-pair.yaw.w; }
    out.pitch=2.f*std::atan2(pair.view.x,pair.view.w)*vibehack_aim::kDegrees;
    out.yaw=vibehack_aim::wrap(2.f*std::atan2(pair.yaw.y,pair.yaw.w)*vibehack_aim::kDegrees);
    return std::isfinite(out.pitch)&&std::isfinite(out.yaw)&&std::fabs(out.pitch)<89.5f;
}

bool write_aim_rotations(uint64_t local, const vibehack_aim::Solution& desired,
                         bool& pivot_a, bool& pivot_b, bool& readback_ok,
                         bool& pitch_rig_applied) {
    pivot_a = pivot_b = readback_ok = pitch_rig_applied = false;
    const uint64_t cls = class_at(v100::aim_component_typeinfo);
    if (!plausible(cls)) { set_status("Vision controller TypeInfo unavailable"); return false; }
    const uint64_t controller = find_player_component(local, cls);
    if (!obj_ptr(controller) || !exact_class(controller, cls)) {
        set_status("Vision controller not resolved"); return false;
    }
    const uint64_t state = rpm<uint64_t>(controller + aim_dump110::kAimComponentRotations);
    const uint64_t state_class = class_at(aim_dump110::kRotationClassTypeInfo);
    if (!obj_ptr(state) || !plausible(state_class) || !exact_class(state, state_class)) {
        set_status("Vision kgd rotation state not resolved"); return false;
    }

    RotationPair prior{};
    if (!mem_read(state + aim_dump110::kRotationView, &prior, sizeof(prior)) ||
        !valid_rotation(prior)) {
        set_status("Vision current rotation unreadable"); return false;
    }
    RotationPair target{
        {desired.view.x, desired.view.y, desired.view.z, desired.view.w},
        {desired.horizontal.x, desired.horizontal.y, desired.horizontal.z, desired.horizontal.w}};
    // Preserve the Unity quaternion sign exactly as Curtis does. q and -q are
    // equivalent rotations, but forcing a sign flip can disturb interpolation.
    if (prior.view.w < 0.f) {
        target.view.x = -target.view.x; target.view.y = -target.view.y;
        target.view.z = -target.view.z; target.view.w = -target.view.w;
    }
    if (prior.yaw.w < 0.f) {
        target.yaw.x = -target.yaw.x; target.yaw.y = -target.yaw.y;
        target.yaw.z = -target.yaw.z; target.yaw.w = -target.yaw.w;
    }
    if (!valid_rotation(target)) {
        set_status("Vision target rotation invalid"); return false;
    }
    // Validated target adapter: readback confirms the memory write only.
    if (!wpm<RotationPair>(state + aim_dump110::kRotationView, target)) {
        set_status("Vision rotation write failed"); return false;
    }
    RotationPair readback{};
    readback_ok = mem_read(state + aim_dump110::kRotationView, &readback, sizeof(readback)) &&
                  std::memcmp(&readback, &target, sizeof(target)) == 0;

    if (!readback_ok) {
        set_status("Vision rotation readback mismatch"); return false;
    }

    // Curtis rig semantics: the first Transform is local pitch (X, index 1),
    // the second is local yaw (Y, index 0). Unlike character skeleton bones,
    // the camera rig has INLINE TRS entries in the native hierarchy.
    // Never write until both wrappers, indices, hierarchy, quaternion shapes
    // and yaw agreement have been verified against the current kgd sample.
    const uint64_t pitch_transform = rpm<uint64_t>(controller + aim_dump110::kAimPivotFirst);
    const uint64_t yaw_transform = rpm<uint64_t>(controller + aim_dump110::kAimPivotSecond);
    const float current_yaw = vibehack_aim::wrap(
        2.f * std::atan2(prior.yaw.y, prior.yaw.w) * vibehack_aim::kDegrees);
    const char* rig_failure = "unknown";
    uint32_t rig_stride = 0;
    const bool axes_ok = vision_curtis_axes::write_pair(
        pitch_transform, yaw_transform, desired.pitch, desired.yaw,
        current_yaw, pivot_a, pivot_b, &rig_failure, &rig_stride);
    pitch_rig_applied = axes_ok && pivot_a && pivot_b;
    if (!pitch_rig_applied &&
        (std::strcmp(rig_failure, "session-changed") == 0 ||
         std::strcmp(rig_failure, "rollback") == 0)) {
        // A session transition or failed rollback is not safe for fallback
        // writes. Do not access another process/object generation here.
        set_status("Curtis rig write aborted: session or rollback");
        if (diag::every(last_pivot_log, 2000))
            diag::log("AIMPIVOT", "Curtis inline rig stopped=%s; fallback suppressed",
                      rig_failure);
        pivot_a = pivot_b = false;
        return false;
    }
    if (!pitch_rig_applied) {
        // Preserve the already-working VISION yaw channel when the Curtis
        // rig cannot be validated. Do NOT report the vertical axis as fixed.
        const Vector4 yaw = target.yaw;
        aim_transform_writer::VerificationFailure second_failure{};
        auto old_pivot = [&yaw](uint64_t managed,
                         aim_transform_writer::VerificationFailure& failure) {
            if (!obj_ptr(managed)) {
                failure = aim_transform_writer::VerificationFailure::InvalidInput;
                return false;
            }
            const uint64_t native = rpm<uint64_t>(managed + v100::unity_cached_ptr);
            return aim_transform_writer::write_verified_world_rotation(native, yaw, 1.f, &failure);
        };
        // Never overwrite the pitch node with yaw: the old dual-yaw write
        // prevented this same rig from becoming eligible for a later XY pass.
        pivot_a = false;
        pivot_b = old_pivot(yaw_transform, second_failure);
        if (diag::every(last_pivot_log, 2000))
            diag::log("AIMPIVOT", "Curtis inline rig rejected=%s stride=0x%x; fallback Vision body yaw=%d(%s), pitch untouched",
                rig_failure, rig_stride, int(pivot_b),
                aim_transform_writer::failure_name(second_failure));
    }
    if (diag::every(last_write_log, 1000))
        diag::log("AIMW", "core=Curtis adapter=%s state=0x%llx readback=%d yaw_pivot=%d pitch_pivot=%d camera_pitch_effect=unverified",
            pitch_rig_applied ? "Curtis-inline-rig" : "Vision-yaw-fallback",
            static_cast<unsigned long long>(state), int(readback_ok),
            int(pivot_b), int(pitch_rig_applied));
    return true;
}

} // namespace

// The auto-fire consumer shares the same live collision reader as Aim.
// Fail closed if the world or session is unavailable.
bool combat::prepare_visibility(std::uint64_t local) {
    update_live_visibility(true, local);
    return obj_ptr(local) && visibility_session.pid == proc::pid &&
           visibility_session.epoch == memv2::engine().epoch() &&
           native_awall::ready(visibility_session.world);
}
bool combat::line_of_sight(std::uint64_t local, const Vector3& eye,
                           const Vector3& target) {
    if (!obj_ptr(local) || local != visuals::local_player_address() ||
        !obj_ptr(visibility_session.world) ||
        visibility_session.pid != proc::pid ||
        visibility_session.epoch != memv2::engine().epoch()) return false;
    return trace_sight(visibility_session.world, nvec(eye), nvec(target));
}

combat::CameraWrite combat::write_camera_orientation(std::uint64_t local,
                                                     float yaw, float pitch) {
    CameraWrite out{};
    if (!obj_ptr(local) || !std::isfinite(yaw) || !std::isfinite(pitch) ||
        std::fabs(yaw) > 180.f || std::fabs(pitch) > 89.f) return out;
    vibehack_aim::Solution desired{};
    desired.view = vibehack_aim::view_quaternion(yaw, pitch);
    desired.horizontal = vibehack_aim::yaw_quaternion(yaw);
    desired.valid = true;
    bool pitch_rig = false;
    out.wrote = write_aim_rotations(local, desired, out.pivot_a,
                                   out.pivot_b, out.readback, pitch_rig);
    out.pitch_applied = pitch_rig;
    return out;
}

const char* combat::work_stage_name() { return work_stage.load(std::memory_order_acquire); }
const char* combat::status_label() { return state_label; }
const char* combat::temporal_status_label() {
    return "Curtis aim worker; independent inline pitch/yaw rig gated by runtime validation";
}
void combat::set_input_context(InputContext context) noexcept {
    input_context = context;
    if (!context.game_foreground) {
        frame_state = {};
        locked_id = 0;
        fire_state.reset();
    }
}
void combat::stop_input() noexcept {
    input_context = {};
    frame_state = {};
    locked_id = 0;
    fire_state.reset();
    if (independent_worker_live) {
        vision_aim_worker::shutdown();
        independent_worker_live = false;
    }
}
void combat::tick() {
    StageGuard work;
    aim_simple_controls::normalize();
    const long long now = diag::now_ms();
    if (!cfg::aim::enabled || !input_context.game_foreground ||
        visuals::gameplay_paused() || ui::bar::g_open) {
        if (independent_worker_live) {
            vision_aim_worker::shutdown();
            independent_worker_live = false;
        }
        const bool silent_visible = cfg::silent::enabled && cfg::silent::visible_check &&
            input_context.game_foreground && !visuals::gameplay_paused() &&
            !ui::bar::g_open;
        update_live_visibility(silent_visible,
            silent_visible ? visuals::local_player_address() : 0);
        frame_state = {};
        locked_id = 0;
        fire_state.reset();
        set_status("Inactive");
        return;
    }
    work.set("camera-snapshot");
    if (!visuals::camera_valid()) { set_status("Camera unavailable"); return; }
    const auto camera = visuals::camera_telemetry();
    if (camera.source != 1 || camera.age_ms < 0 || camera.age_ms > 150 ||
        !camera.address || !camera.sample_id) {
        set_status("Waiting for direct camera frame"); return;
    }
    const std::uint64_t local = visuals::local_player_address();
    const std::uint32_t net_id = visuals::local_network_id();
    if (!obj_ptr(local) || !net_id || !player::local(local)) {
        set_status("Local player unavailable"); return;
    }
    const std::uint64_t epoch = memv2::engine().epoch();
    if (session_pid != proc::pid || session_lib != proc::lib ||
        session_local != local || session_net_id != net_id ||
        session_epoch != epoch) {
        session_pid = proc::pid;
        session_lib = proc::lib;
        session_local = local;
        session_net_id = net_id;
        session_epoch = epoch;
        frame_state = {};
        locked_id = 0;
        fire_state.reset();
        diag::log("AIM", "VibeHack session pid=%d net=%u epoch=%llu",
                  session_pid, net_id, static_cast<unsigned long long>(epoch));
    }
    const bool require_los = cfg::aim::visible_check;
    update_live_visibility(require_los, local);
    if (cfg::aim::fire_check) {
        work.set("shot-activation");
        aim_fire_check::Observation observation{};
        const char* detail = "unknown";
        const bool valid = read_ammo_snapshot(local, net_id, epoch, observation, detail);
        const auto decision = fire_state.observe(valid ? &observation : nullptr, now);
        if (diag::every(last_fire_log, 1500))
            diag::log("AIMFIRE", "allowed=%d reason=%s source=%s",
                      int(decision.allow), aim_fire_check::reason_name(decision.reason), detail);
        if (!decision.allow) { set_status("Waiting for observed shot"); return; }
    } else {
        fire_state.reset();
    }
    vibehack_aim::Vec3 eye{}, forward{};
    if (!read_view(visuals::view_matrix(), eye, forward)) {
        set_status("Invalid view basis"); return;
    }
    work.set("target-selection");
    const Selection selected = choose_target(local, eye, forward, locked_id);
    if (require_los && diag::every(last_visible_log, 2000)) {
        const auto live = native_awall::info();
        diag::log("AIMLOS", "found=%d clear=%u blocked=%u unknown=%u ready=%d scene=%s",
                  int(selected.present), selected.clear, selected.blocked, selected.unknown,
                  int(live.ready), live.scene.c_str());
    }
    if (!selected.present) {
        locked_id = 0;
        if (diag::every(last_aim_idle_log, 2500))
            diag::log("AIMSTATE", "no_target candidates=%zu invalid=%u team=%u no_bone=%u no_projection=%u outside_fov=%u blocked=%u unknown=%u smooth_ms=%.0f mask=%d",
                      visuals::aim_candidates().size(), selected.invalid, selected.team,
                      selected.no_bone, selected.no_projection, selected.outside_fov,
                      selected.blocked, selected.unknown, cfg::aim::smooth_ms,
                      cfg::aim::bone_mask);
        set_status("No eligible target");
        return;
    }
    // Submit an immutable, bounded request to the independent worker. No
    // ImGui, visuals caches, remote reads or writes occur on its thread.
    vision_aim_worker::Request request{};
    request.pid = proc::pid; request.base = proc::lib; request.epoch = epoch;
    request.local = local; request.local_id = net_id;
    request.camera = camera.address; request.sample = camera.sample_id;
    request.submitted_ms = now; request.eye = eye; request.forward = forward;
    request.current_verified=read_kgd_angles(local,request.current);
    request.mode = {std::clamp(cfg::aim::target_mode, 0, 2),
        vibehack_aim::fov_radius_pixels(std::clamp(cfg::aim::fov, 1.f, 85.f),
            g_sh, std::fabs(visuals::proj_matrix().m22)),
        std::clamp(cfg::aim::max_dist, 1.f, 600.f)};
    request.elapsed_seconds = vibehack_aim::elapsed_seconds(frame_state, now);
    request.smooth_ms = cfg::aim::smooth_ms;
    request.sticky = cfg::aim::sticky_target;
    request.locked_id = locked_id;
    request.candidates = selected.pool;
    // Poll before submitting: this consumes a completed prior request while
    // allowing the worker to process the new one concurrently with rendering.
    vision_aim_worker::Result result{};
    const bool completed = vision_aim_worker::service().poll(result);
    independent_worker_live |= vision_aim_worker::service().submit(std::move(request));
    if (!completed || !result.found) {
        set_status("Independent aim worker pending");
        return;
    }
    const auto& stamped = result.identity;
    if (stamped.pid != proc::pid || stamped.base != proc::lib ||
        stamped.epoch != epoch || stamped.local != local ||
        stamped.local_id != net_id || stamped.camera != camera.address ||
        stamped.sample > camera.sample_id || now < stamped.submitted_ms ||
        now - stamped.submitted_ms > 120 ||
        !vibehack_aim::can_command(frame_state, now, stamped.camera,
                                   stamped.sample, camera.age_ms, camera.source)) {
        set_status("Independent aim result stale");
        return;
    }
    const auto& solution = result.solution;
    if (std::hypot(solution.yaw_delta, solution.pitch_delta) < .15f) {
        set_status("Aligned"); return;
    }
    // A fresh session identity is required immediately before writing.
    if (session_pid != proc::pid || session_lib != proc::lib ||
        session_epoch != memv2::engine().epoch() ||
        visuals::local_player_address() != local ||
        visuals::local_network_id() != net_id) {
        frame_state = {};
        locked_id = 0;
        set_status("Session changed"); return;
    }
    work.set("controller-write");
    frame_state.last_attempt_ms = now;
    bool pivot_a = false, pivot_b = false, readback = false, pitch_rig = false;
    const bool wrote = write_aim_rotations(local, solution, pivot_a, pivot_b,
                                            readback, pitch_rig);
    if (!wrote || !readback || (!pivot_a && !pivot_b)) {
        set_status("Camera adapter write not confirmed");
        if (diag::every(last_aim_log, 1500))
            diag::log("AIM", "write=%d readback=%d pivot=%d/%d pitch_effect=unverified",
                      int(wrote), int(readback), int(pivot_a), int(pivot_b));
        return;
    }
    frame_state.last_camera = camera.address;
    frame_state.last_sample = camera.sample_id;
    frame_state.last_command_ms = now;
    locked_id = cfg::aim::sticky_target ? result.target.id : 0;
    set_status(pitch_rig ? "Curtis inline XY rig issued; camera response unverified"
                         : "Vision horizontal fallback; pitch rig unavailable");
    if (diag::every(last_aim_log, 1500))
        diag::log("AIM", "adapter=%s core=Curtis target=%u dyaw=%.3f dpitch=%.3f smooth_ms=%.0f readback=%d pivot=%d/%d camera_effect=unverified",
                  pitch_rig ? "Curtis-inline-rig" : "Vision-yaw-fallback",
                  result.target.id, solution.yaw_delta, solution.pitch_delta,
                  cfg::aim::smooth_ms, int(readback), int(pivot_a), int(pivot_b));
}
