// SilentAim orientation attempt, adapted from Nexura target selection and
// Wolsaw's eir orientation approach. All game memory work is on a bounded
// background worker. No recoil/accuracy writes and no camera pivots.
// Collider metadata inspection runs on its OWN worker. It validates region
// labels but never pretends to know the native collider's world-space center.
#include "native_silent_aim.hpp"
#include "silent_target_policy.hpp"
#include "silent_fov_overlay.hpp"
#include "silent_angles.hpp"
#include "silent_orientation.hpp"
#include "../game/math.hpp"
#include "silent_hitbox_reader.hpp"
#include "silent_hitbox_region_cache.hpp"
#include "visuals.hpp"
#include "../game/math.hpp"
#include "../other/diag.hpp"
#include "../other/memory_async_pipeline.hpp"
#include "../ui/cfg.hpp"
#include "imgui.h"
#include <atomic>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>

namespace {
char current_status[176] = "Disabled";
int last_pid = -1;
uint64_t last_epoch = 0;
uint32_t last_local_id = 0;
long long last_submit_ms = 0;
long long last_hitbox_submit_ms = 0;
// Region membership is structural metadata; it stays meaningful across a
// short target switch when PID/epoch/generation and network identity agree.
// This cache never stores a world-space collider center.
std::atomic<bool> s_armed{false};
std::atomic<uint64_t> s_blocked_epoch{0};
std::atomic<uint64_t> s_generation{1};
std::atomic<uint32_t> s_live_target{0};

void state(const char* msg) {
    if (std::strncmp(current_status, msg, sizeof(current_status)) == 0) return;
    std::snprintf(current_status, sizeof(current_status), "%s", msg);
    // Explicit blockers in the log instead of a silent return. Limit rapid
    // status changes to avoid writing megabytes during camera recovery.
    static long long last_status_log_ms = 0;
    if (diag::every(last_status_log_ms, 1200))
        diag::log("SILENT", "stage=%s", current_status);
}
struct Request {
    int pid{-1}; uint64_t base{}, epoch{}, local{}, enemy{};
    uint32_t local_id{}, enemy_id{};
    silent_angles::Vec3 eye{}, forward{}, root{};
    float max_angle{};
    int bone{};
    long long region_measured_ms{};
    int human_bone{-1};
    bool region_confirmed{};
    uint64_t generation{};
    bool require_bone{}, apply_orientation{};
    long long sampled_at{}, submitted_at{};
};
struct HitboxRequest {
    int pid{-1}; uint64_t base{}, epoch{}, object{}, generation{};
    uint32_t net_id{};
    int bone{};
    long long sampled_at_ms{};
};
using HitboxReply = silent_hitbox_region_cache::Entry;
HitboxReply calculate_hitbox(const HitboxRequest& req) {
    HitboxReply reply{};
    reply.pid=req.pid; reply.epoch=req.epoch; reply.generation=req.generation;
    reply.object=req.object; reply.net_id=req.net_id; reply.bone=req.bone;
    auto& memory = memv2::engine();
    if (req.pid <= 0 || !req.base || req.epoch != memory.epoch() ||
        req.pid != memory.pid() || req.base != memory.base() ||
        !obj_ptr(req.object)) return reply;
    const long long started = diag::now_ms();
    // The ESP position expires quickly, but hitbox *membership* only changes
    // with the avatar/session. Do not discard a structurally valid lookup just
    // because it needed more than one position-refresh interval to complete.
    if (req.sampled_at_ms <= 0 || started < req.sampled_at_ms ||
        started - req.sampled_at_ms > 1300) return reply;
    const auto hitbox = silent_hitbox_reader::sample(req.object, req.net_id, req.bone);
    uint32_t confirmed = 0;
    const long long finished = diag::now_ms();
    const bool accepted = hitbox.confirmed && finished >= started &&
        finished - started <= 2000 && req.epoch == memory.epoch() &&
        req.pid == memory.pid() &&
        req.generation == s_generation.load(std::memory_order_acquire) &&
        memory.read_value(req.object + v100::net_object_id, confirmed) &&
        confirmed == req.net_id;
    static thread_local long long last_hitbox_log = 0;
    if (diag::every(last_hitbox_log, 2500))
        diag::log("SILENTHITBOX", "target=%u status=%s region=%d entries=%zu valid=%zu unique=%zu "
                  "accepted=%d scan_ms=%lld center=unavailable",
                  req.net_id, silent_hitbox_reader::reason_name(hitbox.reason),
                  req.bone, hitbox.entries, hitbox.valid_entries, hitbox.unique_regions,
                  int(accepted), finished - started);
    if (!accepted) return reply;
    reply.valid = true;
    reply.human_bone = hitbox.human_bone;
    reply.collider = hitbox.collider;
    reply.measured_ms = diag::now_ms();
    return reply;
}
memv2::LatestPipeline<HitboxRequest, HitboxReply>& hitbox_worker() {
    static memv2::LatestPipeline<HitboxRequest, HitboxReply> pipeline(calculate_hitbox);
    return pipeline;
}
// Validated region metadata can be reused across brief target switches,
// but never across PID, network ID, generation or the freshness deadline.
silent_hitbox_region_cache::Cache region_cache;
struct Reply {
    int pid{-1}; uint64_t epoch{};
    uint32_t local_id{}, enemy_id{};
    char message[176] = "Waiting for worker";
};
Reply calculate(const Request& req) {
    Reply out{};
    out.pid = req.pid; out.epoch = req.epoch;
    out.local_id = req.local_id; out.enemy_id = req.enemy_id;
    auto note = [&](const char* why) {
        std::snprintf(out.message, sizeof(out.message), "%s", why); return out;
    };
    auto& memory = memv2::engine();
    auto session = [&] { return req.pid > 0 && req.base && req.epoch == memory.epoch() &&
        req.pid == memory.pid() && req.base == memory.base(); };
    auto fresh = [&] { const auto now = diag::now_ms();
        return req.submitted_at <= now && now - req.submitted_at <= 210 &&
               req.sampled_at <= now && now - req.sampled_at <= 220; };
    if (!session() || !fresh() || !obj_ptr(req.local) || !obj_ptr(req.enemy) ||
        s_generation.load(std::memory_order_acquire) != req.generation)
        return note("Outdated session/target snapshot");
    uint32_t local_id = 0, target_id = 0;
    if (!memory.read_value(req.local + v100::net_object_id, local_id) ||
        !memory.read_value(req.enemy + v100::net_object_id, target_id) ||
        local_id != req.local_id || target_id != req.enemy_id) return note("Player identity changed");

    const long long region_age = diag::now_ms() - req.region_measured_ms;
    const bool region_valid = req.region_confirmed && req.region_measured_ms > 0 &&
        region_age >= 0 && region_age <= silent_hitbox_region_cache::kMaxRegionAgeMs &&
        silent_hitbox_policy::matching_region(req.bone, req.human_bone);
    if (!region_valid && req.require_bone)
        return note("Waiting for matching live HitBoxCollider");
    // A validated Collider reference establishes region identity ONLY.
    // Native Collider.bounds is not available in this external reader, so
    // the aim point remains an estimated world-space height.
    const auto target = silent_angles::Vec3{
        req.root.x, req.root.y + silent_hitbox_reader::kEstimates[req.bone], req.root.z};
    const float dx = target.x - req.eye.x, dy = target.y - req.eye.y, dz = target.z - req.eye.z;
    const float length = std::hypot(dx, std::hypot(dy, dz));
    const float flen = std::hypot(req.forward.x, std::hypot(req.forward.y, req.forward.z));
    if (!(length > .01f && flen > .01f) || !std::isfinite(length)) return note("Invalid target direction");
    const float dot = std::clamp((dx*req.forward.x + dy*req.forward.y + dz*req.forward.z)/(length*flen), -1.f, 1.f);
    const float angle = std::acos(dot) * silent_angles::kRadToDeg;
    if (!std::isfinite(angle) || angle > req.max_angle) return note("Bone outside angular FOV");
    silent_orientation::Pair orientation{};
    silent_angles::Delta delta{};
    if (!silent_orientation::for_target(req.eye, target, req.forward, orientation, delta))
        return note("Invalid quaternion");
    if (!req.apply_orientation) {
        std::snprintf(out.message, sizeof(out.message),
            "Hitbox=%s center=estimated yaw=%+.1f pitch=%+.1f | write OFF",
            region_valid ? "confirmed" : "unknown", delta.yaw_deg, delta.pitch_deg);
        return out;
    }
    if (!s_armed.load(std::memory_order_acquire) || !fresh() || !session() ||
        s_generation.load(std::memory_order_acquire) != req.generation ||
        s_live_target.load(std::memory_order_acquire) != req.enemy_id)
        return note("Orientation write cancelled/stale");
    const uint64_t klass = class_at(v100::ios_typeinfo);
    const uint64_t controller = obj_ptr(klass) ? find_player_component(req.local, klass) : 0;
    // The exact eir+0x10/+0x20 pair is already used in AL's normal Aimbot.
    // Do not write camera transforms, WeaponPart.RecoilState, or spread fields.
    const uint64_t aim_state = obj_ptr(controller) ? rpm<uint64_t>(controller + 0x38) : 0;
    if (!obj_ptr(aim_state)) return note("Camera aim-state unavailable");
    silent_orientation::Pair before{};
    if (!memory.read(aim_state + 0x10, &before, sizeof(before)) ||
        !silent_orientation::valid_quaternion(before.view) ||
        !silent_orientation::valid_quaternion(before.yaw))
        return note("Camera aim-state not validated");
    uint32_t confirm_local{}, confirm_target{};
    if (!memory.read_value(req.local + v100::net_object_id, confirm_local) ||
        !memory.read_value(req.enemy + v100::net_object_id, confirm_target) ||
        confirm_local != req.local_id || confirm_target != req.enemy_id ||
        !session() || !fresh() || !s_armed.load(std::memory_order_acquire) ||
        s_generation.load(std::memory_order_acquire) != req.generation ||
        s_live_target.load(std::memory_order_acquire) != req.enemy_id)
        return note("Identity/sample changed before write");
    // Read the previous write one game update later. Immediate readback says
    // only that bytes were written; delayed deviation shows whether the game
    // itself replaces them. Neither observation proves shot redirection.
    struct LastOrientation {
        uint64_t state{}, epoch{};
        uint32_t local_id{};
        silent_orientation::Pair desired{};
        long long time_ms{};
    };
    static thread_local LastOrientation previous;
    bool checked_delayed = false;
    float delayed_drift_deg = 0.f;
    const long long before_write_ms = diag::now_ms();
    if (previous.state == aim_state && previous.epoch == req.epoch &&
        previous.local_id == req.local_id && previous.time_ms > 0 &&
        before_write_ms - previous.time_ms >= 20) {
        silent_orientation::Pair observed{};
        if (memory.read(aim_state + 0x10, &observed, sizeof(observed)) &&
            silent_orientation::valid_quaternion(observed.view)) {
            const Vector4& a = observed.view;
            const Vector4& b = previous.desired.view;
            const float dot = std::clamp(std::fabs(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w), 0.f, 1.f);
            delayed_drift_deg = 2.f * std::acos(dot) * silent_angles::kRadToDeg;
            checked_delayed = std::isfinite(delayed_drift_deg);
        }
    }
    const auto wr = memory.write(aim_state + 0x10, &orientation, sizeof(orientation));
    silent_orientation::Pair readback{};
    const bool verified = wr && memory.read(aim_state + 0x10, &readback, sizeof(readback)) &&
        std::memcmp(&orientation, &readback, sizeof(orientation)) == 0;
    if (verified)
        previous = {aim_state, req.epoch, req.local_id, orientation, diag::now_ms()};
    else
        previous = {};
    if (!verified) {
        s_armed.store(false, std::memory_order_release);
        s_blocked_epoch.store(req.epoch, std::memory_order_release);
    }
    std::snprintf(out.message, sizeof(out.message),
        "Hitbox=%s center=estimated write=%s | hit effect unverified",
        region_valid ? "confirmed" : "unknown", verified ? "verified" : "unconfirmed");
    static thread_local long long last_log_ms = 0;
    if (diag::every(last_log_ms, 1400))
        diag::log("SILENT2", "target=%u region=%d human_bone=%d hitbox=%d center_exact=0 write=%d readback=%d "
                  "delayed_check=%d drift_deg=%.2f yaw=%.1f pitch=%.1f",
            req.enemy_id, req.bone, req.human_bone, int(region_valid), int(bool(wr)), int(verified),
            int(checked_delayed), delayed_drift_deg, delta.yaw_deg, delta.pitch_deg);
    return out;
}
memv2::LatestPipeline<Request, Reply>& worker() {
    static memv2::LatestPipeline<Request, Reply> job(calculate);
    return job;
}
}
namespace native_silent_aim {
const char* status() { return current_status; }
void pause() {
    s_generation.fetch_add(1, std::memory_order_acq_rel);
    s_live_target.store(0, std::memory_order_release);
    s_armed.store(false, std::memory_order_release);
    s_blocked_epoch.store(0, std::memory_order_release);
    region_cache.clear();
    last_hitbox_submit_ms = 0;
    state("Disabled");
}
void shutdown() { pause(); worker().shutdown(); hitbox_worker().shutdown(); }

// UI-only: drawn once per ImGui frame by main.cpp, not from the target worker.
// Must not depend on camera validity, player identity, target discovery, or
// cfg::silent::enabled. A user can preview the configured FOV independently.
void draw_fov_overlay() {
    // Log the inactive state too. Absence of all SILENTFOV messages now means
    // the UI draw path was not entered, not merely that Draw FOV was unchecked.
    if (!cfg::silent::draw_fov) {
        static long long last_disabled_log = 0;
        if (diag::every(last_disabled_log, 15000))
            diag::log("SILENTFOV", "on=0 enabled=%d (Draw FOV checkbox disabled)",
                      int(cfg::silent::enabled));
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();
    const float width = io.DisplaySize.x > 0.f ? io.DisplaySize.x : g_sw;
    const float height = io.DisplaySize.y > 0.f ? io.DisplaySize.y : g_sh;
    const auto layout = silent_fov_overlay::layout(
        cfg::silent::fov, cfg::camera::fov, width, height);
    if (!layout.valid) return;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    const ImVec2 centre(layout.cx, layout.cy);
    // The geometry is the same as the target policy. When FOV exceeds the
    // viewport, the full ring physically lies outside the visible surface.
    if (layout.visible_ring) {
        draw->AddCircle(centre, layout.radius_px, IM_COL32(0, 0, 0, 190), 0, 3.5f);
        draw->AddCircle(centre, layout.radius_px, IM_COL32(255, 210, 40, 245), 0, 2.0f);
    } else {
        // Do not invent a smaller aiming FOV. Tell the user that the actual
        // angular FOV is wider than the screen, using a visible small label.
        draw->AddText(ImVec2(centre.x - 64.f, 24.f), IM_COL32(255, 210, 40, 245),
                      "Silent FOV exceeds screen");
    }
    static long long last = 0;
    if (diag::every(last, 10000))
        diag::log("SILENTFOV", "on=1 enabled=%d deg=%.1f radius=%.1f viewport=%.0fx%.0f visible=%d",
                  int(cfg::silent::enabled), cfg::silent::fov, layout.radius_px,
                  width, height, int(layout.visible_ring));
}

void tick() {
    if (!cfg::silent::enabled) { pause(); return; }
    // Never compete with normal Aimbot's controller orientation writes.
    if (cfg::aim::enabled && cfg::silent::apply_orientation) {
        s_armed.store(false, std::memory_order_release);
        state("Disable Aimbot to apply SilentAim orientation"); return;
    }
    static long long last_heartbeat = 0;
    if (diag::every(last_heartbeat, 5000)) {
        const auto camera = visuals::camera_telemetry();
        diag::log("SILENT", "enabled=1 apply=%d require_bone=%d bone=%d fov=%.0f "
                  "pid=%d local=0x%llx local_id=%u paused=%d camera=%d camera_age=%lld enemies=%zu",
                  int(cfg::silent::apply_orientation), int(cfg::silent::require_bone),
                  cfg::silent::bone, cfg::silent::fov, proc::pid,
                  (unsigned long long)visuals::local_player_address(),
                  visuals::local_network_id(), int(visuals::gameplay_paused()),
                  camera.source, camera.age_ms, visuals::enemies().size());
    }
    const int pid = proc::pid;
    auto& memory = memv2::engine();
    const uint64_t epoch = memory.epoch();
    const uint32_t local_id = visuals::local_network_id();
    if (pid != last_pid || local_id != last_local_id || epoch != last_epoch) {
        s_armed.store(false, std::memory_order_release);
        s_generation.fetch_add(1, std::memory_order_acq_rel);
        s_live_target.store(0, std::memory_order_release);
        last_pid = pid; last_local_id = local_id; last_epoch = epoch;
        state("Session changed: waiting for fresh snapshot"); return;
    }
    const uint64_t local = visuals::local_player_address();
    if (pid <= 0 || !local_id || !obj_ptr(local) || visuals::gameplay_paused()) {
        s_armed.store(false, std::memory_order_release);
        state("Waiting for live local player"); return;
    }
    if (!visuals::camera_valid()) {
        s_armed.store(false, std::memory_order_release);
        state("Waiting for fresh camera"); return;
    }
    const float radius = silent_target_policy::radius_px(cfg::silent::fov, cfg::camera::fov, g_sh);
    const auto& view = visuals::view_matrix();
    const auto& proj = visuals::proj_matrix();
    const float cx = g_sw * .5f, cy = g_sh * .5f;
    const long long now = diag::now_ms();
    float best_r2 = radius * radius;
    const visuals::EnemyData* selected = nullptr;
    unsigned eligible_count = 0, projected_count = 0;
    const int bone = std::clamp(cfg::silent::bone, 0, 4);
    const silent_angles::Vec3 eye{
        -(view.m11*view.m41 + view.m12*view.m42 + view.m13*view.m43),
        -(view.m21*view.m41 + view.m22*view.m42 + view.m23*view.m43),
        -(view.m31*view.m41 + view.m32*view.m42 + view.m33*view.m43)};
    const silent_angles::Vec3 forward{-view.m13, -view.m23, -view.m33};
    for (const auto& enemy : visuals::enemies()) {
        if (!enemy.net_id || !obj_ptr(enemy.object) ||
            !silent_target_policy::eligible(enemy.health, enemy.distance,
                cfg::silent::max_dist, enemy.sampled_at_ms, now)) continue;
        ++eligible_count;
        // Screen-space prefilter from the snapshot. Bone refinement happens in the worker.
        const Vector3 estimate(enemy.position.x,
            enemy.position.y + silent_hitbox_reader::kEstimates[bone], enemy.position.z);
        ImVec2 screen;
        if (!world_to_screen(estimate, view, proj, screen)) continue;
        ++projected_count;
        const float dx = screen.x-cx, dy = screen.y-cy, score = dx*dx+dy*dy;
        if (score < best_r2) { best_r2 = score; selected = &enemy; }
    }
    Reply reply;
    if (worker().poll(reply) && selected && reply.pid == pid && reply.epoch == epoch &&
        reply.local_id == local_id && reply.enemy_id == selected->net_id)
        state(reply.message);
    if (!selected) {
        s_live_target.store(0, std::memory_order_release);
        s_armed.store(false, std::memory_order_release);
        if (visuals::enemies().empty()) state("No enemies in current roster");
        else if (eligible_count == 0) state("No fresh targets within max distance");
        else if (projected_count == 0) state("Camera matrix cannot project eligible targets");
        else state("Fresh targets outside configured FOV");
        return;
    }
    // Poll independently of which target is selected *now*. A valid reply for
    // another target is retained briefly and may be reused only for the same
    // live identity and requested region.
    HitboxReply hitbox_reply{};
    if (hitbox_worker().poll(hitbox_reply) && hitbox_reply.valid &&
        hitbox_reply.pid == pid && hitbox_reply.epoch == epoch &&
        hitbox_reply.generation == s_generation.load(std::memory_order_acquire))
        region_cache.remember(hitbox_reply);
    if (now - last_hitbox_submit_ms >= 110) {
        HitboxRequest hreq{};
        hreq.pid=pid; hreq.base=proc::lib; hreq.epoch=epoch;
        hreq.object=selected->object; hreq.net_id=selected->net_id;
        hreq.generation=s_generation.load(std::memory_order_acquire);
        hreq.bone=bone;
        hreq.sampled_at_ms=selected->sampled_at_ms;
        if (hitbox_worker().submit(hreq)) last_hitbox_submit_ms=now;
    }
    const HitboxReply* matched_hitbox = region_cache.find(pid, epoch,
        s_generation.load(std::memory_order_acquire), selected->object,
        selected->net_id, bone, now);
    const bool have_region = matched_hitbox != nullptr && obj_ptr(matched_hitbox->collider);
    if (cfg::silent::require_bone && !have_region) {
        s_live_target.store(0, std::memory_order_release);
        s_armed.store(false, std::memory_order_release);
        state("Waiting for matching HitBoxCollider region");
        return;
    }
    const bool blocked = s_blocked_epoch.load(std::memory_order_acquire) == epoch;
    s_live_target.store(selected->net_id, std::memory_order_release);
    s_armed.store(cfg::silent::apply_orientation && !cfg::aim::enabled && !blocked,
                  std::memory_order_release);
    if (blocked) {
        state("Orientation blocked after readback mismatch; toggle SilentAim OFF/ON");
        return;
    }
    if (now-last_submit_ms < 33) return;
    last_submit_ms = now;
    Request req;
    req.pid=pid; req.base=proc::lib; req.epoch=epoch;
    req.local=local; req.local_id=local_id;
    req.enemy=selected->object; req.enemy_id=selected->net_id;
    req.eye=eye; req.forward=forward;
    req.root={selected->position.x,selected->position.y,selected->position.z};
    req.bone=bone; req.generation=s_generation.load(std::memory_order_acquire);
    req.region_confirmed=have_region;
    if (have_region) {
        req.human_bone=matched_hitbox->human_bone;
        req.region_measured_ms=matched_hitbox->measured_ms;
    }
    req.require_bone=cfg::silent::require_bone;
    req.apply_orientation=cfg::silent::apply_orientation && !cfg::aim::enabled;
    req.max_angle=cfg::silent::fov;
    req.sampled_at=selected->sampled_at_ms; req.submitted_at=now;
    if (!worker().submit(req)) state("Orientation worker busy");
}
}
