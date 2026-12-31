
// ================================================================================
// ESP system ported from Wolsaw into AL architecture.
// Keeps AL's throttled discovery + shared accessors.
// Adds: gradient, glow, snapline, headdot, 3D box, HP gradient,
//       weapon icon font (wiconFont).
// ================================================================================

#include "visuals.hpp"
#include "native_anti_aim.hpp"
#include "native_recoil.hpp"
#include "aim_candidate_gate.hpp"
#include "../game/game.hpp"
#include "../game/math.hpp"
#include "../game/player.hpp"
#include "../game/spectator_esp_policy.hpp"
#include "esp_box_geometry.hpp"
#include "esp_box_tint.hpp"
#include "esp_health_trail.hpp"
#include "esp_line_geometry.hpp"
#include "esp_reference_geometry.hpp"
#include "live_rig_reader.hpp"
#include "rig_render_policy.hpp"
#include "rig_visual_policy.hpp"
#include "rig_motion_diagnostic.hpp"
#include "skeleton_head_ring.hpp"
#include "rig_load_policy.hpp"
#include "../game/name_prefetch_policy.hpp"
#include "../game/esp_live_policy.hpp"
#include "../game/esp_stats_payload.hpp"
#include "../game/esp_bootstrap_policy.hpp"
#include "../other/memory_async_pipeline.hpp"
#include "../other/frame_metrics.hpp"
#include "../other/frame_snapshot_policy.hpp"
#include "feature_consumers.hpp"
#include "../game/weapon_names.hpp"
#include "../ui/weapon_icon.hpp"
#include "../ui/theme/theme.hpp"
#include "../ui/cfg.hpp"
#include "../protect/oxorany.hpp"
#include "imgui.h"
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <string>
#include <cstring>
#include <cstdio>
#include <atomic>
#include <array>
#include <limits>
#include <future>
#include <chrono>

extern ImFont* espFont;
extern ImFont* wiconFont;

// Draw only the current live objects. Old geometry is never cached or faded.
namespace {
// Atomic substage is diagnostic only; the render/input thread owns ImGui.
enum class EspStage : unsigned char { Idle, Registry, Players,
                                      Camera, LiveRead, Rendering };
std::atomic<EspStage> s_esp_stage{EspStage::Idle};
bool s_remote_sampling_allowed = true;
// Rendering quality changes, never the coordinate/identity calculations.
bool s_low_detail = false;
// Render the skeleton only after both the Curtis GPU pass and the fallback
// chams pass. Background draw commands remain behind the ImGui menu.
struct DeferredSkeletonLine {
    ImVec2 a{}, b{};
    ImU32 ink{};
    float width{};
    bool outline{};
};
struct DeferredSkeletonJoint {
    ImVec2 center{};
    ImU32 ink{};
    float radius{};
    bool outline{};
};
struct DeferredSkeletonHead {
    ImVec2 center{};
    ImU32 ink{};
    float radius{};
    bool outline{};
};
std::vector<DeferredSkeletonLine> s_skeleton_lines;
std::vector<DeferredSkeletonJoint> s_skeleton_joints;
std::vector<DeferredSkeletonHead> s_skeleton_heads;
constexpr std::size_t kMaxSkeletonSegments = 2048;
constexpr std::size_t kMaxSkeletonJoints = 2048;
constexpr std::size_t kMaxSkeletonHeads = 64;

// These counters are updated on the draw/UI thread, using worker result timings.
frame_metrics::Counter s_geometry_ms, s_live_ms, s_camera_ms;
struct StageReset {
    ~StageReset() { s_esp_stage.store(EspStage::Idle, std::memory_order_relaxed); }
};
// Preview changes offsets relative to the actor's unmodified screen box.
ImVec2 esp_offset(cfg::esp_style::Offset v,float w,float h) {
    return ImVec2(v.x*w,v.y*h);
}
ImVec2 esp_plus(ImVec2 a,ImVec2 b) { return ImVec2(a.x+b.x,a.y+b.y); }


// Only immutable requests cross the worker boundary. The worker never reads
// the mutable Unity transform cache, game globals or ImGui state.
struct EspActorRequest {
    uint64_t object{};
    uint32_t net_id{};
    std::array<uint64_t, 8> transform_objects{};
    size_t transform_count{};
};
struct EspReadRequest {
    int pid{-1};
    uint64_t base{}, epoch{};
    uint32_t round{};
    uint64_t local{};
    uint32_t local_id{};
    uint64_t stats_class{};
    player::TransformLayout layout{};
    std::vector<EspActorRequest> actors;
};
struct EspActorSample {
    uint64_t object{};
    uint32_t expected_id{}, net_id{};
    Vector3 position{};
    int health{};
    bool identity_valid{}, position_valid{}, health_valid{};
    long long sample_ms{};
};
struct EspReadResult {
    int pid{-1};
    uint64_t base{}, epoch{};
    uint32_t round{};
    bool stale{};
    double worker_ms{};
    bool local_changed{};
    size_t stats_reads{}, valid_health{};
    std::vector<EspActorSample> actors;
};

EspReadResult sample_esp_memory(const EspReadRequest& request) {
    const auto started = frame_metrics::clock::now();
    EspReadResult result;
    result.pid = request.pid;
    result.base = request.base;
    result.epoch = request.epoch;
    result.round = request.round;
    auto& engine = memv2::engine();
    if (request.pid <= 0 || !request.base || request.epoch != engine.epoch() ||
        request.pid != engine.pid() || request.base != engine.base()) {
        result.stale = true;
        return result;
    }
    uint32_t current_local_id{};
    if (request.local && request.local_id) {
        if (!engine.read_value(request.local + v100::net_object_id, current_local_id) ||
            current_local_id != request.local_id) {
            result.local_changed = true;
            return result;
        }
    }
    const size_t n = std::min(size_t(16), request.actors.size());
    struct Fields { uint32_t net_id{}; uint64_t stats{}; };
    std::array<Fields, 16> raw{};
    std::array<bool, 16> hp_valid{};
    std::array<int, 16> health_values{};
    std::vector<memv2::ReadOp> ops;
    ops.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        ops.push_back({request.actors[i].object + v100::net_object_id, &raw[i].net_id, sizeof(uint32_t)});
        ops.push_back({request.actors[i].object + v100::player_stats, &raw[i].stats, sizeof(uint64_t)});
    }
    const auto statuses = engine.read_batch(ops);

    // For each identity-validated player, retrieve the managed Stats header
    // and HP in ONE bounded read (class at +0, HP at +0x10 for this profile).
    // The previous path used two separate reads per player on every 25 ms
    // sample; failed reads and wrong classes never refresh cached health.
    using StatsBytes = esp_stats_payload::Bytes<static_cast<size_t>(v100::stats_hp)>;
    std::array<StatsBytes, 16> stats{};
    std::vector<memv2::ReadOp> stats_ops;
    std::vector<size_t> stats_indices;
    stats_ops.reserve(n);
    stats_indices.reserve(n);
    if (request.stats_class) for (size_t i = 0; i < n; ++i) {
        const auto& actor = request.actors[i];
        if (!statuses[2 * i] || !statuses[2 * i + 1] || !actor.net_id ||
            raw[i].net_id != actor.net_id || !raw[i].stats) continue;
        stats_indices.push_back(i);
        stats_ops.push_back({raw[i].stats, stats[i].data(), stats[i].size()});
    }
    result.stats_reads = stats_ops.size();
    const auto stats_status = engine.read_batch(stats_ops);
    for (size_t k = 0; k < stats_indices.size(); ++k) {
        const size_t i = stats_indices[k];
        int value{};
        if (stats_status[k] && esp_stats_payload::decode<static_cast<size_t>(v100::stats_hp)>(
                stats[i], request.stats_class, value)) {
            health_values[i] = value;
            hp_valid[i] = true;
            ++result.valid_health;
        }
    }
    result.actors.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const auto& actor = request.actors[i];
        EspActorSample sample;
        sample.object = actor.object;
        sample.expected_id = actor.net_id;
        sample.net_id = raw[i].net_id;
        sample.identity_valid = statuses[2 * i] && statuses[2 * i + 1] &&
            actor.net_id && raw[i].net_id == actor.net_id;
        if (!sample.identity_valid) {
            result.actors.push_back(sample);
            continue;
        }
        if (hp_valid[i]) {
            sample.health = health_values[i];
            sample.health_valid = true;
        }
        // Transform layout/managed handles are copied by the UI beforehand;
        // decode_transform is a pure read that doesn't mutate layout caches.
        if (sample.health_valid && sample.health > 0 &&
            request.layout.pid == request.pid && request.layout.data_offset >= 0) {
            for (size_t j = 0; j < actor.transform_count; ++j) {
                uint64_t native{};
                if (!engine.read_value(actor.transform_objects[j] + v100::unity_cached_ptr, native) ||
                    !plausible(native)) continue;
                Vector3 pos{};
                if (player::decode_transform(native, request.layout.data_offset,
                        request.layout.index_offset, request.layout.entries_offset,
                        request.layout.parents_offset, pos) &&
                    player::reliable_transform_position(pos)) {
                    sample.position = pos;
                    sample.position_valid = true;
                    break;
                }
            }
        }
        sample.sample_ms = diag::now_ms();
        result.actors.push_back(sample);
        if (engine.epoch() != request.epoch) {
            result.stale = true;
            result.actors.clear();
            return result;
        }
    }
    result.stale = engine.epoch() != request.epoch;
    if (result.stale) result.actors.clear();
    result.worker_ms = frame_metrics::elapsed(started);
    return result;
}
memv2::LatestPipeline<EspReadRequest, EspReadResult>& esp_sampler() {
    static memv2::LatestPipeline<EspReadRequest, EspReadResult> pipeline(sample_esp_memory);
    return pipeline;
}

// The full player transform walk can take >1 second on a cold Unity hierarchy.
// Run it on a dedicated thread with *thread-local* transform state; the draw
// thread consumes immutable, epoch-stamped samples only. Nothing in this
// pipeline writes to game memory or touches ImGui.
struct RosterRequest {
    int pid{-1};
    uint64_t base{}, epoch{};
    uint32_t round{};
    uint64_t stats_class{};
    std::vector<uint64_t> players;
};
struct RosterActor {
    uint64_t object{};
    uint32_t net_id{};
    uint8_t team{}, is_local{};
    int hp{};
    bool hp_valid{}, position_valid{};
    Vector3 position{};
    long long sampled_ms{};
    std::array<uint64_t,8> transforms{};
    size_t transform_count{};
};
struct RosterResult {
    int pid{-1}; uint64_t base{}, epoch{}; uint32_t round{};
    bool stale{true};
    long long worker_ms{};
    player::TransformLayout layout{};
    std::vector<RosterActor> actors;
    size_t local_count{}, team_count{}, hp_count{}, positioned_count{}, transform_count{};
};
RosterResult sample_roster(const RosterRequest& req) {
    RosterResult out;
    out.pid=req.pid; out.base=req.base; out.epoch=req.epoch; out.round=req.round;
    const long long started=diag::now_ms();
    auto& engine=memv2::engine();
    auto valid_session=[&] {
        return req.pid>0 && req.base && engine.pid()==req.pid &&
            engine.base()==req.base && engine.epoch()==req.epoch;
    };
    if (!valid_session()) return out;
    for (uint64_t object: req.players) {
        if (!valid_session()) { out.actors.clear(); return out; }
        if (!obj_ptr(object)) continue;
        RosterActor a;
        a.object=object;
        uint64_t stats{};
        if (!engine.read_value(object+v100::net_object_id,a.net_id) || !a.net_id ||
            !engine.read_value(object+v100::player_team,a.team) ||
            !engine.read_value(object+v100::player_local,a.is_local) ||
            a.is_local>1) continue;
        if (req.stats_class && engine.read_value(object+v100::player_stats,stats) &&
            stats) {
            uint64_t klass{};
            if (engine.read_value(stats,klass) && klass==req.stats_class) {
                uint16_t hp[3]{};
                if (engine.read(stats+v100::stats_hp,hp,sizeof(hp)) &&
                    hp[2] && hp[2]<=10000 && hp[0]<=hp[2]) {
                    a.hp=hp[0]; a.hp_valid=true;
                }
            }
        }
        // Worker-owned caches are thread-local, never shared with ImGui.
        a.position=player::position(object);
        a.position_valid=player::reliable_transform_position(a.position);
        auto it=player::g_transform_cache.find(object);
        if (it!=player::g_transform_cache.end() && it->second.id==a.net_id)
            for (uint64_t t:it->second.transforms) {
                if (a.transform_count==a.transforms.size()) break;
                if (plausible(t)) a.transforms[a.transform_count++]=t;
            }
        // A respawn may recycle this address while a long hierarchy probe
        // is running; never publish the result under the old net ID.
        uint32_t confirmed_id{};
        if(!engine.read_value(object+v100::net_object_id,confirmed_id) ||
            confirmed_id!=a.net_id) continue;
        a.sampled_ms=diag::now_ms();
        out.local_count += a.is_local ? 1 : 0;
        out.team_count += a.team == 1 || a.team == 2 ? 1 : 0;
        out.hp_count += a.hp_valid ? 1 : 0;
        out.positioned_count += a.position_valid ? 1 : 0;
        out.transform_count += a.transform_count;
        out.actors.push_back(a);
    }
    out.layout=player::g_transform_layout;
    out.stale=!valid_session();
    out.worker_ms=diag::now_ms()-started;
    if(out.stale) out.actors.clear();
    return out;
}
memv2::LatestPipeline<RosterRequest,RosterResult>& roster_sampler() {
    static memv2::LatestPipeline<RosterRequest,RosterResult> pipeline(sample_roster);
    return pipeline;
}

// Camera discovery, including native sweeps, is exclusively worker-owned.
// Results are value snapshots. ImGui never enumerates camera components.
struct CameraRequest {
    int pid{-1}; uint64_t base{}, epoch{}, player{};
    uint32_t round{}, player_id{};
    int pivot{}, rotation_source{};
    float eye_height{}, fov{}, aspect{};
    bool spectator{}, fallback_only{};
    uint64_t previous_camera{};
    int previous_view_off{-1}, previous_proj_off{-1};
};
struct CameraResult {
    int pid{-1}; uint64_t base{}, epoch{}, player{};
    uint32_t round{}, player_id{};
    bool stale{true};
    long long worker_ms{};
    long long completed_ms{};
    uint64_t main_native{};
    std::vector<uint64_t> natives;
    std::vector<camera_candidate> cameras;
};
CameraResult sample_cameras(const CameraRequest& req) {
    CameraResult out;
    out.pid=req.pid; out.base=req.base; out.epoch=req.epoch;
    out.round=req.round; out.player=req.player; out.player_id=req.player_id;
    const long long started=diag::now_ms();
    auto& e=memv2::engine();
    auto valid=[&] {
        return req.pid>0 && req.base && req.player &&
            e.pid()==req.pid && e.base()==req.base && e.epoch()==req.epoch;
    };
    if(!valid()) return out;
    uint32_t id{};
    if(!e.read_value(req.player+v100::net_object_id,id) || id!=req.player_id)
        return out;
    if(req.fallback_only && !req.spectator) {
        out.cameras=player::camera_fallback_candidates(req.player,req.pivot,
            req.eye_height,req.rotation_source,req.fov,req.aspect);
    } else {
        // Native/player camera discovery stays asynchronous. During spectator
        // transitions the reference actor may be another teammate, so its
        // controller does not necessarily own the rendered main camera.
        out.cameras=camera_candidates(req.player,false);
        if(!req.spectator) {
            uint64_t native{}; matrix view{}, proj{};
            if(main_camera_matrices(req.player,native,view,proj)) {
                const bool present=std::any_of(out.cameras.begin(),out.cameras.end(),
                    [&](const camera_candidate& c){return c.address==native;});
                if(!present) out.cameras.push_back({native,view,proj,
                    g_main_cam.view_off,g_main_cam.proj_off});
            }
        }
        // Revalidate the last rendered native camera rather than discarding
        // it when the owner vanishes. Never reuse its old matrices: the read
        // must succeed in the current memory-engine epoch.
        if(req.spectator && plausible(req.previous_camera) &&
           req.previous_view_off >= 0 && req.previous_proj_off >= 0 &&
           req.previous_view_off <= 0x400 && req.previous_proj_off <= 0x400) {
            uint64_t head_before{}, head_after{};
            matrix view{}, projection{};
            if(e.read_value(req.previous_camera,head_before) && plausible(head_before) &&
               e.read(req.previous_camera + uint64_t(req.previous_view_off),&view,sizeof(view)) &&
               e.read(req.previous_camera + uint64_t(req.previous_proj_off),&projection,sizeof(projection)) &&
               e.read_value(req.previous_camera,head_after) && head_before==head_after &&
               esp_live_policy::camera_pair_valid(view,projection)) {
                const bool present=std::any_of(out.cameras.begin(),out.cameras.end(),
                    [&](const camera_candidate& c){return c.address==req.previous_camera;});
                if(!present) out.cameras.push_back({req.previous_camera,view,projection,
                    req.previous_view_off,req.previous_proj_off});
            }
        }
        const bool valid_native=std::any_of(out.cameras.begin(),out.cameras.end(),
            [](const camera_candidate& c){return c.address && c.view_off>=0 && c.proj_off>=0 &&
                esp_live_policy::camera_pair_valid(c.view,c.projection);});
        // Cached native pointers alone are NOT live-camera evidence. That
        // previously blocked all fallback candidates after the local actor
        // was removed from the roster.
        if(spectator_esp_policy::needs_camera_fallback(valid_native)) {
            auto fallback=player::camera_fallback_candidates(req.player,req.pivot,
                req.eye_height,req.rotation_source,req.fov,req.aspect);
            out.cameras.insert(out.cameras.end(),fallback.begin(),fallback.end());
        }
        // As a LAST resort, incrementally discover actual native cameras.
        // This scan is worker-owned, token-bucket bounded, and is independent
        // of the player-registry scanner (which remains HOLDING).
        if(req.spectator && (!valid_native || g_native_cameras.empty())) {
            scan_native_camera();
            for(uint64_t native : g_native_cameras) {
                matrix view{}, projection{};
                if(!native_camera_read(native,view,projection) ||
                   !esp_live_policy::camera_pair_valid(view,projection)) continue;
                const bool present=std::any_of(out.cameras.begin(),out.cameras.end(),
                    [&](const camera_candidate& c){return c.address==native;});
                if(!present) out.cameras.push_back({native,view,projection,
                    int(v100::camera_view),int(v100::camera_projection)});
            }
        }
        out.natives=g_native_cameras;
        // A cached first-person main camera is not necessarily the current
        // spectator camera. Do not assign its gameplay scoring bonus.
        out.main_native=!req.spectator && std::any_of(out.cameras.begin(),out.cameras.end(),
            [](const camera_candidate& c){return c.address && c.address==g_main_cam.native &&
                c.view_off>=0 && c.proj_off>=0;}) ? g_main_cam.native : 0;
    } // full candidate discovery
    out.cameras.erase(std::remove_if(out.cameras.begin(),out.cameras.end(),
        [](const camera_candidate& c){
            return !esp_live_policy::camera_pair_valid(c.view,c.projection);
        }),out.cameras.end());
    uint32_t confirmed_id{};
    out.stale=!valid() || !e.read_value(req.player+v100::net_object_id,confirmed_id) ||
        confirmed_id!=req.player_id;
    out.completed_ms=diag::now_ms();
    out.worker_ms=out.completed_ms-started;
    if(out.stale) out.cameras.clear();
    return out;
}
memv2::LatestPipeline<CameraRequest,CameraResult>& camera_sampler() {
    static memv2::LatestPipeline<CameraRequest,CameraResult> pipeline(sample_cameras);
    return pipeline;
}

// Native camera matrices are sampled off the ImGui thread. A kernel read
// that waits on the remote process must never block touch input or swap.
struct CameraMatrixRequest {
    int pid{-1};
    uint64_t base{}, epoch{}, address{};
    int view_off{-1}, proj_off{-1};
    long long submitted_ms{};
};
struct CameraMatrixResult {
    CameraMatrixRequest request{};
    matrix view{}, projection{};
    long long sampled_ms{};
    bool valid{};
};
CameraMatrixResult sample_camera_matrices(const CameraMatrixRequest& request) {
    CameraMatrixResult out;
    out.request = request;
    auto& engine = memv2::engine();
    auto session_ok = [&]() {
        return request.pid > 0 && request.base && request.address &&
            engine.pid() == request.pid && engine.base() == request.base &&
            engine.epoch() == request.epoch;
    };
    if (!session_ok() || request.view_off < 0 || request.proj_off < 0) return out;
    if (request.proj_off == request.view_off + int(sizeof(matrix))) {
        struct { matrix view, projection; } pair{};
        if (engine.read(request.address + uint64_t(request.view_off), &pair, sizeof(pair))) {
            out.view = pair.view;
            out.projection = pair.projection;
            out.valid = esp_live_policy::camera_pair_valid(out.view, out.projection);
        }
    } else {
        out.valid = engine.read(request.address + uint64_t(request.view_off),
                                &out.view, sizeof(out.view)) &&
            engine.read(request.address + uint64_t(request.proj_off),
                        &out.projection, sizeof(out.projection)) &&
            esp_live_policy::camera_pair_valid(out.view, out.projection);
    }
    out.sampled_ms = diag::now_ms();
    // A read held by the kernel for too long may no longer represent the
    // currently displayed frame. Reject it instead of promoting stale data.
    out.valid = out.valid && session_ok() && request.submitted_ms > 0 &&
        out.sampled_ms >= request.submitted_ms &&
        out.sampled_ms - request.submitted_ms <= 200;
    return out;
}
memv2::LatestPipeline<CameraMatrixRequest,CameraMatrixResult>& camera_matrix_sampler() {
    static memv2::LatestPipeline<CameraMatrixRequest,CameraMatrixResult> pipeline(sample_camera_matrices);
    return pipeline;
}

// Inventory/weapon graph walks can also take an entire frame on an Android
// process. Sample at most one of each off-thread; never enqueue unbounded work.
struct EquipmentCandidate { uint64_t object{}; uint32_t id{}; };
struct EquipmentRequest {
    int pid{-1}; uint64_t base{},epoch{}; uint32_t round{};
    EquipmentCandidate weapon{}, bomb{};
};
struct EquipmentResult {
    int pid{-1}; uint64_t base{},epoch{}; uint32_t round{};
    bool stale{true}, weapon_valid{},bomb_valid{};
    EquipmentCandidate weapon{},bomb{};
    int weapon_id{-1};
    bomb_inventory::State bomb_state{bomb_inventory::State::Unknown};
    long long finished_ms{};
};
EquipmentResult sample_equipment(const EquipmentRequest& req) {
    EquipmentResult out;
    out.pid=req.pid; out.base=req.base; out.epoch=req.epoch;
    out.round=req.round; out.weapon=req.weapon; out.bomb=req.bomb;
    auto& e=memv2::engine();
    auto valid=[&] { return e.pid()==req.pid && e.base()==req.base &&
        e.epoch()==req.epoch && req.pid>0 && req.base; };
    if(!valid()) return out;
    auto same=[&](EquipmentCandidate c) {
        uint32_t id{};
        return c.object && c.id && e.read_value(c.object+v100::net_object_id,id) && id==c.id;
    };
    if(same(req.weapon)) {
        out.weapon_id=player::equipped_weapon_id(req.weapon.object);
        out.weapon_valid=same(req.weapon);
    }
    if(valid() && same(req.bomb)) {
        out.bomb_state=player::bomb_in_inventory(req.bomb.object);
        out.bomb_valid=same(req.bomb);
    }
    out.stale=!valid(); out.finished_ms=diag::now_ms();
    return out;
}
memv2::LatestPipeline<EquipmentRequest,EquipmentResult>& equipment_sampler() {
    static memv2::LatestPipeline<EquipmentRequest,EquipmentResult> pipeline(sample_equipment);
    return pipeline;
}

// Independent read-only worker. Never block the existing ESP geometry worker.
struct RigRequest {
    int pid{-1}; uint64_t base{},epoch{},generation{}; uint32_t round{};
    uint64_t object{}; uint32_t id{}; Vector3 root{};
    player::TransformLayout layout{};
};
struct RigResult { RigRequest req{}; rig_snapshot::Pose pose{}; player::TransformLayout chosen{}; bool valid{}, identity_lost{}; };
RigResult sample_rig(const RigRequest& req) {
    RigResult out; out.req=req;
    auto& e=memv2::engine();
    if(e.pid()!=req.pid || e.base()!=req.base || e.epoch()!=req.epoch) return out;
    live_rig_reader::AcquisitionStats stats{};
    player::TransformLayout chosen{};
    const char* error=live_rig_reader::sample(req.base,req.object,req.id,req.root,req.layout,out.pose,stats,chosen);
    out.identity_lost=error && (std::strcmp(error,"actor-identity")==0 || std::strcmp(error,"actor-changed")==0);
    out.valid=!error && e.epoch()==req.epoch && e.pid()==req.pid && e.base()==req.base;
    if(out.valid) out.chosen=chosen;
    static long long last_log=0;
    if(diag::every(last_log,3000)) diag::log("RIG", "id=%u valid=%d reason=%s refs=%d native=%d decoded=%d nearby=%d links=%d connected=%d central=%d layouts=%d data=0x%x index=0x%x entries=0x%x parents=0x%x",req.id,int(out.valid),error?error:"live-dictionary",stats.refs,stats.native,stats.decoded,stats.nearby,stats.links,stats.connected,stats.central,stats.layouts,chosen.data_offset,chosen.index_offset,chosen.entries_offset,chosen.parents_offset);
    return out;
}
struct RigBatchRequest {
    std::array<RigRequest,rig_render_policy::kBatchCapacity> items{};
    size_t count{}, start{};
    std::array<size_t,rig_render_policy::kBatchCapacity> cursor_after{};
};
struct RigBatchResult {
    std::array<RigResult,rig_render_policy::kBatchCapacity> items{};
    size_t count{}, requested_count{}, start{};
    long long work_ms{};
};
RigBatchResult sample_rig_batch(const RigBatchRequest& req) {
    RigBatchResult out; out.start=req.start; out.requested_count=req.count;
    const auto start=diag::now_ms();
    for(size_t i=0;i<req.count;++i) {
        if(i && diag::now_ms()-start>=rig_render_policy::kWorkBudgetMs) break;
        out.items[out.count++]=sample_rig(req.items[i]);
        out.start=req.cursor_after[i];
    }
    out.work_ms=diag::now_ms()-start;
    return out;
}
memv2::LatestPipeline<RigBatchRequest,RigBatchResult>& rig_sampler() {
    static memv2::LatestPipeline<RigBatchRequest,RigBatchResult> worker(sample_rig_batch);
    return worker;
}
std::unordered_map<uint64_t,RigResult> s_rigs;
struct RigVisualTransition {
    rig_snapshot::Pose previous{};
    Vector3 previous_root{};
    long long started_ms{};
};
std::unordered_map<uint64_t,RigVisualTransition> s_rig_transitions;
uint64_t s_rig_generation=0;
size_t s_rig_actor_count=0;
size_t s_rig_cursor=0;
rig_render_policy::BatchThroughput s_rig_throughput;
long long s_rig_submit=0, s_rig_interval=rig_load_policy::kInitialSubmitIntervalMs;

using enemy_frame = visuals::EnemyData;
std::vector<enemy_frame> s_enemies;
esp_health_trail::Cache s_health_trail;
std::vector<enemy_frame> s_aim_candidates; // separate from filtered ESP enemies
std::vector<enemy_frame> s_bomb_candidates;
struct bomb_entry {
    uint32_t net_id = 0;
    bomb_inventory::State status = bomb_inventory::State::Unknown;
    long long read_at = 0;
};
std::unordered_map<uint64_t, bomb_entry> s_bomb_cache;
size_t s_bomb_next = 0;
long long s_bomb_last_sample = 0;
struct weapon_entry { uint32_t net_id = 0; int weapon_id = -1; const char* weapon_name = nullptr; long long read_at = 0; };
std::unordered_map<uint64_t, weapon_entry> s_weapon_cache;
size_t s_weapon_next = 0;
int s_weapon_pid = -1;
uint64_t s_weapon_lib = 0;
long long s_weapon_last_sample = 0;
uint64_t s_local_player = 0;
// A verified live actor used only as a camera reference while spectating.
// Never represent this actor as the local player or enable combat for it.
uint64_t s_camera_reference = 0;
uint32_t s_camera_reference_id = 0;
bool s_spectator_esp_active = false;
Vector3 s_local_pos{};
int s_local_team = 0;
uint64_t s_selected_camera = 0;
long long s_last_camera_discovery = 0;
unsigned s_camera_read_failures = 0;
int s_camera_source = 0;
long long s_camera_fresh_ms = 0;
long long s_live_geometry_ms = 0;
long long s_last_live_submit_ms = 0;
long long s_last_live_ready_ms = 0;
uint64_t s_camera_sample_id = 0;
int s_selected_view_off = -1;
int s_selected_proj_off = -1;
matrix s_view{}, s_proj{};
int s_enemies_count = 0, s_alive_count = 0, s_positioned_count = 0;
enum class LifeState { Unknown, Alive, Dead };
LifeState s_life = LifeState::Unknown;
int s_life_pid = -1;
uint64_t s_life_lib = 0;
int s_zero_hp_samples = 0, s_positive_hp_samples = 0;
uint32_t s_previous_local_id = 0;
long long s_last_valid_life_ms = 0;
uint32_t s_round_generation = 0;
std::unordered_map<uint64_t,RosterActor> s_roster_cache;
player::TransformLayout s_roster_layout{};

void pause_active_visuals() {
    ++s_rig_generation; s_rigs.clear(); s_rig_transitions.clear(); s_rig_cursor=0; s_rig_throughput.reset(); s_rig_submit=0; s_rig_actor_count=0; s_rig_interval=rig_load_policy::kInitialSubmitIntervalMs;
    s_enemies.clear();
    s_health_trail.clear();
    s_aim_candidates.clear();
    s_bomb_candidates.clear();
    s_bomb_cache.clear();
    s_weapon_cache.clear();
    s_roster_cache.clear();
    s_roster_layout={};
    s_local_player = 0;
    s_camera_reference = 0;
    s_camera_reference_id = 0;
    s_spectator_esp_active = false;
    s_selected_camera = 0;
    s_selected_view_off = -1;
    s_selected_proj_off = -1;
    s_camera_read_failures = 0;
    s_camera_source = 0;
    s_camera_fresh_ms = 0;
    s_live_geometry_ms = 0;
    s_last_live_submit_ms = 0;
    s_last_live_ready_ms = 0;
    s_camera_sample_id = 0;
    s_last_camera_discovery = 0;
    g_camera = 0;
}
}

static void esp_wait(const char* stage) {
    static long long last = 0;
    if (diag::every(last, 5000)) diag::log("WAIT", "ESP blocked at: %s", stage);
}

// FOV ring follows its independent visibility toggle.
static void draw_fov_circle(float angular_fov, const ImVec4& color, float thickness) {
    if (g_sw <= 0.f || g_sh <= 0.f) return;
    // Wolsaw FOV display: angular radius converted through camera projection.
    const float projection_scale = std::fabs(visuals::proj_matrix().m22);
    if (!std::isfinite(projection_scale) || projection_scale < 0.01f) return;
    const float focal_px = g_sh * 0.5f * projection_scale;
    const float radius_angle = std::clamp(angular_fov, 1.f, 85.f) * 0.0174532925f;
    float radius = std::tan(radius_angle) * focal_px;
    if (!std::isfinite(radius)) return;
    radius = std::clamp(radius, 4.f, g_sh * 4.f);

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 centre(g_sw * .5f, g_sh * .5f);
    const ImU32 line = IM_COL32(int(color.x * 255), int(color.y * 255),
                               int(color.z * 255), int(color.w * 255));
    dl->AddCircle(centre, radius, IM_COL32(0, 0, 0, int(140 * color.w)), 0, thickness + 1.5f);
    dl->AddCircle(centre, radius, line, 0, thickness);
}

static void draw_enabled_fov_circles() {
    if (cfg::aim::draw_fov)
        draw_fov_circle(cfg::aim::fov, cfg::aim::fov_col, cfg::aim::fov_thickness);
}

const char* visuals::work_stage_name() {
    switch (s_esp_stage.load(std::memory_order_relaxed)) {
        case EspStage::Registry: return "registry";
        case EspStage::Players: return "player-snapshot";
        case EspStage::Camera: return "camera-search";
        case EspStage::LiveRead: return "live-memory-reads";
        case EspStage::Rendering: return "overlay-draw";
        default: return "idle";
    }
}

static bool has_esp_visuals() {
    return cfg::esp::box || cfg::esp::health || cfg::esp::distance ||
           cfg::esp::weapon || cfg::esp::target_line || cfg::esp::bomber ||
           cfg::esp::snapline || cfg::esp::headdot || cfg::esp::skeleton ||
           cfg::esp::box_3d || cfg::esp::offscreen || cfg::radar::enabled ||
           cfg::esp::floating_damage || cfg::esp::damage_marker ||
           cfg::esp::china_hat || cfg::esp::target_highlight ||
           cfg::chams::enabled;
}

bool visuals::needs_live_render() {
    return has_esp_visuals() || cfg::aim::draw_fov || cfg::silent::enabled || cfg::trigger::enabled ||
           cfg::exploits::anti_aim;
}

bool visuals::gameplay_paused() { return s_life != LifeState::Alive; }
bool visuals::local_player_dead() { return s_life == LifeState::Dead; }
bool visuals::spectator_esp_active() { return s_spectator_esp_active && s_selected_camera != 0; }
void visuals::stop_async() {
    const auto started=diag::now_ms();
    esp_sampler().shutdown();
    roster_sampler().shutdown();
    camera_sampler().shutdown();
    camera_matrix_sampler().shutdown();
    equipment_sampler().shutdown();
    rig_sampler().shutdown();
    ++s_rig_generation; s_rigs.clear(); s_rig_transitions.clear(); s_rig_actor_count=0;
    s_skeleton_lines.clear(); s_skeleton_joints.clear();
    s_rig_throughput.reset();
    const auto elapsed=diag::now_ms()-started;
    if(elapsed>100) diag::log("ESP", "worker shutdown took %lldms",elapsed);
}

void visuals::set_remote_sampling_allowed(bool allowed) {
    s_remote_sampling_allowed = allowed;
}

void visuals::draw_skeleton_overlay() {
    if (!cfg::esp::skeleton) {
        s_skeleton_lines.clear();
        s_skeleton_joints.clear();
        s_skeleton_heads.clear();
        return;
    }
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    const int line_alpha = esp_box_geometry::scaled_alpha(150,cfg::esp_style::opacity);
    const int joint_alpha = esp_box_geometry::scaled_alpha(160,cfg::esp_style::opacity);
    for (const auto& line : s_skeleton_lines) {
        if (line.outline)
            draw_list->AddLine(line.a,line.b,IM_COL32(0,0,0,line_alpha),line.width+1.6f);
        draw_list->AddLine(line.a,line.b,line.ink,line.width);
    }
    for (const auto& joint : s_skeleton_joints) {
        if (joint.outline)
            draw_list->AddCircleFilled(joint.center,joint.radius+1.f,
                IM_COL32(0,0,0,joint_alpha),12);
        draw_list->AddCircleFilled(joint.center,joint.radius,joint.ink,
            joint.outline ? 12 : 8);
    }
    for (const auto& head : s_skeleton_heads) {
        if (head.outline)
            draw_list->AddCircle(head.center, head.radius + 1.f,
                IM_COL32(0, 0, 0, line_alpha), 24, 2.6f);
        draw_list->AddCircle(head.center, head.radius, head.ink, 24, 1.7f);
    }
    s_skeleton_lines.clear();
    s_skeleton_joints.clear();
    s_skeleton_heads.clear();
}

void visuals::draw(bool render_overlay, bool low_detail) {
    s_skeleton_lines.clear();
    s_skeleton_joints.clear();
    s_skeleton_heads.clear();
    s_low_detail = low_detail;
    game_reset::feature_stop = []() {
        visuals::stop_async();
        native_anti_aim::pause();
        native_recoil::pause();
    };
    StageReset stage_reset;
    // DeltaTime is the actual time between ImGui frames, including stalls.
    static long long frame_window=0;
    static double frame_sum_ms=0.,frame_peak_ms=0.;
    static unsigned frame_count=0,frame_over_33=0;
    if(cfg::esp::skeleton) {
        const auto tick=diag::now_ms();
        if(!frame_window) frame_window=tick;
        const double dt=double(ImGui::GetIO().DeltaTime)*1000.;
        if(std::isfinite(dt) && dt>0.) {
            ++frame_count; frame_sum_ms+=dt;
            frame_peak_ms=std::max(frame_peak_ms,dt);
            if(dt>33.33) ++frame_over_33;
        }
        if(tick-frame_window>=5000 && frame_count) {
            diag::log("FRAMEPERF","frames=%u fps=%.2f avg_ms=%.2f max_ms=%.2f over_33ms=%u",
                frame_count,1000.*double(frame_count)/frame_sum_ms,
                frame_sum_ms/double(frame_count),frame_peak_ms,frame_over_33);
            frame_window=tick; frame_count=frame_over_33=0; frame_sum_ms=frame_peak_ms=0.;
        }
    } else {
        frame_window=0; frame_count=frame_over_33=0; frame_sum_ms=frame_peak_ms=0.;
    }
    // The library may be remapped while Android retains the same PID.
    // A PID-only reset leaves stale camera/identity state after remaps.
    if (s_life_pid != proc::pid || s_life_lib != proc::lib) {
        s_geometry_ms.reset(); s_live_ms.reset(); s_camera_ms.reset();
        registry_async::service().bind(proc::pid, proc::lib);
        s_local_pos = {};
        s_local_team = 0;
        s_life_pid = proc::pid;
        s_life_lib = proc::lib;
        s_life = LifeState::Unknown;
        s_zero_hp_samples = s_positive_hp_samples = 0;
        s_previous_local_id = 0;
        s_last_valid_life_ms = 0;
        s_round_generation = 0;
        pause_active_visuals();
    }
    // The FOV visual is a screen-space overlay; it is independent from ESP and Aimbot scans.
    if (render_overlay) draw_enabled_fov_circles();

    // A foreground switch makes remote snapshots unnecessary. Leave ImGui
    // responsive but do not submit more player, camera or bone reads.
    static bool remote_was_paused = false;
    static frame_snapshot_policy::Cadence frame_cadence;
    static frame_snapshot_policy::Cadence camera_cadence;
    static long long s_last_discovery = 0;
    if (!s_remote_sampling_allowed) {
        remote_was_paused = true;
        return;
    }
    if (remote_was_paused) {
        remote_was_paused = false;
        frame_cadence.reset();
        camera_cadence.reset();
        s_last_discovery = 0;
        s_last_camera_discovery = 0;
        diag::log("SNAPSHOT", "foreground restored; requesting fresh snapshots");
    }

    const bool any = has_esp_visuals();
    // Remote geometry is needed by independently enabled ESP, Aim and Chams.
    // Chams uses its own toggle; Aim must never be required for its snapshots.
    const bool any_target_scan = cfg::aim::enabled || cfg::silent::enabled ||
                                 cfg::trigger::enabled;
    const bool background_only = name_prefetch_policy::background_only(
        vision_feature_consumers::needs_live_roster(any, any_target_scan,
            cfg::chams::enabled), any_target_scan);
    static bool was_background_only = false;
    static long long last_prefetch_status = 0;
    if (was_background_only && !background_only) {
        // The first visible frame must rebuild live geometry immediately.
        s_last_camera_discovery = 0;
        diag::log("PREFETCH", "ESP display enabled; resuming fresh geometry");
    }
    if (background_only && diag::every(last_prefetch_status, 30000))
        diag::log("PREFETCH", "ESP inactive; low-frequency roster observation only (draw=%d aim=%d)",
                  int(any), int(any_target_scan));
    if (was_background_only && !background_only) {
        s_last_discovery = 0;
        frame_cadence.reset();
        camera_cadence.reset();
    }
    was_background_only = background_only;

    long long now = diag::now_ms();
    static long long last_discovery_metrics = 0;
    if (diag::every(last_discovery_metrics, 5000)) {
        const auto& discovery = registry_async::service();
        diag::log("DISCOVERY_METRICS", "scanner_state=%s held_registry=0x%llx scanner_slices=%llu last_slice_ms=%.2f "
                  "roster_avg_ms=%.2f roster_peak_ms=%.2f "
                  "geometry_avg_ms=%.2f geometry_peak_ms=%.2f "
                  "live_avg_ms=%.2f live_peak_ms=%.2f "
                  "camera_avg_ms=%.2f camera_peak_ms=%.2f",
                  registry_scan_lifecycle::phase_name(discovery.phase()),
                  (unsigned long long)discovery.held_registry(),
                  (unsigned long long)discovery.slices(), discovery.last_slice_ms(),
                  roster_async::metrics.average(), roster_async::metrics.peak(),
                  s_geometry_ms.average(), s_geometry_ms.peak(),
                  s_live_ms.average(), s_live_ms.peak(),
                  s_camera_ms.average(), s_camera_ms.peak());
    }
    const long long discovery_interval = name_prefetch_policy::discovery_interval(
        background_only, any_target_scan,
        s_life == LifeState::Dead, s_life == LifeState::Unknown);
    const bool scheduled_discovery = now - s_last_discovery >= discovery_interval;
    RosterResult roster;
    const bool roster_ready = (!background_only || scheduled_discovery) &&
        roster_sampler().poll(roster) && !roster.stale &&
        roster.pid==proc::pid && roster.base==proc::lib &&
        roster.epoch==memv2::engine().epoch() && roster.round==s_round_generation;
    // Take the clock after polling: a worker can finish during this frame.
    now = diag::now_ms();
    bool full_update = scheduled_discovery || roster_ready;
    // Keep reprojecting the current live roster during death/spectating. A
    // temporary local-flag loss no longer freezes the render until respawn.
    if (background_only && !full_update) return;
    std::vector<uint64_t> Players;
    if (full_update) {
        if (scheduled_discovery) s_last_discovery = now;
        s_esp_stage.store(EspStage::Registry, std::memory_order_relaxed);
        auto current = players();  // Already an async roster cache; no heap walk here.
        if (current.empty() && esp_live_policy::retain_while_roster_empty(
                registry_async_ready(),
                s_camera_reference && s_camera_reference_id && s_selected_camera,
                !s_roster_cache.empty() && !s_enemies.empty(),
                s_camera_fresh_ms, s_live_geometry_ms, now,
                s_spectator_esp_active)) {
            // A transient empty async roster is not evidence of a new match.
            // Keep the already identity-checked samples, within strict TTLs;
            // never reset a healthy camera or the scanner HOLD state.
            full_update = false;
            static long long last_hold_log=0;
            if(diag::every(last_hold_log,3000))
                diag::log("ESPHOLD","short roster gap; retaining validated actors spectator=%d",
                          int(s_spectator_esp_active));
        }
        if (current.empty() && full_update) {
            if (s_life != LifeState::Dead) s_life = LifeState::Unknown;
            pause_active_visuals();
            if (!registry_async_ready()) {
                const auto metadata = g_registry_metadata_state.load(std::memory_order_acquire);
                switch (metadata) {
                    case typeinfo_guard::State::Pending:
                        esp_wait("IL2CPP TypeInfo unresolved; waiting for game initialization"); break;
                    case typeinfo_guard::State::Unreadable:
                        esp_wait("TypeInfo read unavailable; waiting before scanner"); break;
                    case typeinfo_guard::State::Invalid:
                        esp_wait("TypeInfo incompatible with current game profile"); break;
                    case typeinfo_guard::State::Ready:
                        esp_wait("metadata ready; scanning registry on worker"); break;
                    default:
                        esp_wait("waiting for registry scanner initialization"); break;
                }
            } else esp_wait("registry ready; waiting for fresh player roster");
            return;
        }
        // Consume a completed result before submitting newer work. If the
        // worker is busy, continue drawing the previous short-lived geometry.
        if (full_update && roster_ready) {
            s_geometry_ms.add(static_cast<double>(roster.worker_ms));
            static long long last_roster_metric=0;
            if(diag::every(last_roster_metric,5000))
                diag::log("ESPROSTER","ms=%lld actors=%zu local=%zu team_valid=%zu hp_valid=%zu pos_valid=%zu transforms=%zu layout_data=0x%x epoch=%llu",
                    roster.worker_ms,roster.actors.size(),roster.local_count,
                    roster.team_count,roster.hp_count,roster.positioned_count,
                    roster.transform_count,roster.layout.data_offset,
                    (unsigned long long)roster.epoch);
            // Roster identity/transform discovery is not a live frame sample.
            // On first acquisition the worker can spend >250ms walking player
            // transforms, making the earliest (often LOCAL) actor look stale
            // even though the entire result was valid. Use a bounded bootstrap
            // lifetime here; the live ESP draw still uses its strict 220ms TTL.
            size_t rejected_old=0, rejected_missing=0, eligible_local=0;
            for (const auto& a:roster.actors) {
                const bool still_listed =
                    std::find(current.begin(),current.end(),a.object)!=current.end();
                if (!still_listed) ++rejected_missing;
                if (still_listed && !esp_bootstrap_policy::roster_entry_usable(
                    a.net_id,true,a.sampled_ms,now)) ++rejected_old;
                if (!esp_bootstrap_policy::roster_entry_usable(
                    a.net_id,still_listed,a.sampled_ms,now)) continue;
                Players.push_back(a.object);
                eligible_local += (a.is_local != 0);
            }
            // Do not merge a worker snapshot with a newer, incompatible
            // registry selection. This is common during respawn and when the
            // bounded 10-player window rotates. The identity-verified prior
            // frame may live only for its existing short TTL; a fresh worker
            // sample will be requested below.
            if (esp_bootstrap_policy::roster_requires_resample(
                    roster.actors.size(), rejected_missing,
                    roster.local_count, eligible_local)) {
                static long long last_mixed_log=0;
                if(diag::every(last_mixed_log,1000))
                    diag::log("ESPRESAMPLE", "mixed roster snapshots: sampled=%zu accepted=%zu missing=%zu local=%zu local_accepted=%zu; resampling",
                        roster.actors.size(),Players.size(),rejected_missing,
                        roster.local_count,eligible_local);
                Players.clear();
                full_update=false;
                // Schedule another recent roster sample soon, rather than
                // deferring for a full discovery interval.
                s_last_discovery = now - discovery_interval + 100;
            }
            static long long last_gate_log=0;
            if(diag::every(last_gate_log,5000))
                diag::log("ESPBOOT", "roster=%zu accepted=%zu local_accepted=%zu old=%zu missing=%zu worker_ms=%lld",
                    roster.actors.size(),Players.size(),eligible_local,
                    rejected_old,rejected_missing,roster.worker_ms);
        }
        const bool must_resample = roster_ready && !full_update && Players.empty();
        const uint64_t stats_class=(scheduled_discovery || must_resample)
            ? class_at(v100::stats_typeinfo) : 0;
        if(stats_class) {
            RosterRequest req;
            req.pid=proc::pid; req.base=proc::lib;
            req.epoch=memv2::engine().epoch(); req.round=s_round_generation;
            req.stats_class=stats_class;
            req.players=std::move(current);
            roster_sampler().submit(std::move(req));
        }
        if (Players.empty()) {
            full_update=false;  // Never block the draw thread on a cold transform.
        }
        // An async roster may contain player IDs before positions and local
        // ownership become readable. Avoid committing that incomplete frame
        // over a recent, identity-checked snapshot during spectator handoff.
        if (full_update && roster_ready &&
            (roster.positioned_count == 0 ||
             roster.local_count == 0) &&
            esp_live_policy::retain_while_roster_empty(
                registry_async_ready(),
                s_camera_reference && s_camera_reference_id && s_selected_camera,
                !s_roster_cache.empty() && !s_enemies.empty(),
                s_camera_fresh_ms, s_live_geometry_ms, now,
                s_spectator_esp_active)) {
            full_update = false;
            static long long last_partial_log = 0;
            if (diag::every(last_partial_log,3000))
                diag::log("ESPHOLD", "partial roster delayed position=%zu local=%zu spectator=%d",
                          roster.positioned_count, roster.local_count, int(s_spectator_esp_active));
        }
    }
    if (full_update) {
        s_esp_stage.store(EspStage::Players, std::memory_order_relaxed);
        s_roster_cache.clear();
        s_roster_layout=roster.layout;
        for(const auto& a:roster.actors) if(a.net_id) s_roster_cache[a.object]=a;
        const auto roster_actor=[&](uint64_t object)->const RosterActor* {
            for(const auto& a:roster.actors)
                if(a.object==object && a.net_id) return &a;
            return nullptr;
        };
        // The old local NetObject can coexist briefly with its replacement
        // during a round transition. Prefer a live local entry rather than
        // locking on the first stale local flag in registry order.
        uint64_t LocalPlayer = 0;
        int best_local_rank = -1;
        int local_candidates = 0;
        for (uint64_t p : Players) {
            const auto* candidate=roster_actor(p);
            if (!candidate || !candidate->is_local) continue;
            ++local_candidates;
            const int hp=candidate->hp;
            const bool sampled=candidate->hp_valid;
            const int rank = sampled ? (hp > 0 ? 3 : 1) : 2;
            if (rank > best_local_rank) {
                LocalPlayer = p;
                best_local_rank = rank;
            }
        }
        if (!LocalPlayer && s_local_player && s_previous_local_id &&
            (s_local_team == 1 || s_local_team == 2)) {
            // The local-owned flag can drop transiently between round states.
            // Reuse the EXACT previously verified object only if it is still
            // in the current roster with the same net id and verified team.
            // HP=0 is expected during death. Never infer ownership from a
            // different actor or reuse geometry from a vanished object.
            if (spectator_esp_policy::retain_local(
                s_previous_local_id,
                std::find(Players.begin(), Players.end(), s_local_player) != Players.end(),
                rpm<uint32_t>(s_local_player + v100::net_object_id) == s_previous_local_id,
                (roster_actor(s_local_player) &&
                 roster_actor(s_local_player)->team == s_local_team))) {
                // A dead local player has HP=0 by design. Reusing the same
                // roster object is safe for ESP after verifying ID and team;
                // combat still requires a live, locally-owned actor.
                LocalPlayer = s_local_player;
                static long long local_grace_log = 0;
                if (diag::every(local_grace_log, 5000))
                    diag::log("SPECTATOR", "local flag missing; same verified actor retained net=%u", s_previous_local_id);
            }
        }
        // HP=0 is not a usable camera reference. The local NetObject may
        // remain in the registry while its transform has already disappeared.
        const auto* local_for_camera=roster_actor(LocalPlayer);
        const bool live_local_camera=spectator_esp_policy::local_camera_usable(
            LocalPlayer != 0,local_for_camera && local_for_camera->hp_valid,
            local_for_camera ? local_for_camera->hp : 0,
            local_for_camera && local_for_camera->position_valid);
        // A living spectator anchor is a read-only CAMERA reference. It must
        // never be identified as the locally controlled actor.
        uint64_t spectator_anchor = 0;
        if (!live_local_camera && s_spectator_esp_active && s_camera_reference &&
            s_camera_reference != LocalPlayer &&
            (s_local_team == 1 || s_local_team == 2)) {
            const auto* previous=roster_actor(s_camera_reference);
            if(previous && previous->net_id==s_camera_reference_id &&
               previous->hp_valid && previous->hp>0 && previous->position_valid &&
               (previous->team==1 || previous->team==2) &&
               std::find(Players.begin(),Players.end(),s_camera_reference)!=Players.end())
                spectator_anchor=s_camera_reference;
        }
        if (!live_local_camera && !spectator_anchor && (s_previous_local_id || LocalPlayer) &&
            (s_local_team == 1 || s_local_team == 2)) {
            // Prefer another living teammate as the spectator reference.
            // If none survives, a living opponent can still supply a valid
            // world/camera-discovery reference (never ownership or team).
            for (int pass = 0; pass != 2 && !spectator_anchor; ++pass) {
                for (uint64_t p : Players) {
                    if (p==LocalPlayer || !obj_ptr(p)) continue;
                    const auto* sampled=roster_actor(p);
                    if (!sampled) continue;
                    const int team = sampled->team;
                    if (team != 1 && team != 2) continue;
                    if ((pass == 0) != (team == s_local_team)) continue;
                    const int hp = sampled->hp_valid ? sampled->hp : 0;
                    if (hp <= 0) continue;
                    const bool valid_position=sampled->position_valid;
                    if (spectator_esp_policy::use_camera_reference(
                            s_previous_local_id ? s_previous_local_id :
                                (LocalPlayer ? rpm<uint32_t>(LocalPlayer + v100::net_object_id) : 0),
                            s_local_team, hp > 0, valid_position)) {
                        spectator_anchor = p;
                        break;
                    }
                }
            }
        }
        if (!live_local_camera && !spectator_anchor) {
            if (g_round_watchdog.observe_local(false, true, now))
                request_round_registry_recovery("local_player_missing_15s");
            if (s_life != LifeState::Dead) s_life = LifeState::Unknown;
            static long long last_missing_local_log = 0;
            if (diag::every(last_missing_local_log, 5000))
                diag::log("ESPLOCAL", "no live camera anchor: roster=%zu local_flags=%zu valid_teams=%zu positioned=%zu prev_local_id=%u; overlays paused (no guessed ownership)",
                    roster.actors.size(), roster.local_count, roster.team_count,
                    roster.positioned_count, s_previous_local_id);
            pause_active_visuals();
            esp_wait("live local or spectator camera anchor");
            return;
        }
        // A healthy player registry and a verified spectator reference must
        // not trigger a destructive full memory scan just because ownership
        // is temporarily absent during the death camera.
        g_round_watchdog.observe_local(true, true, now);
        const bool spectator_without_local = !LocalPlayer;
        const uint64_t camera_reference = spectator_esp_policy::camera_reference(
            LocalPlayer,live_local_camera,spectator_anchor);
        if (spectator_without_local && s_life == LifeState::Alive)
            s_life = LifeState::Unknown; // pauses aim until live ownership is verified
        if (local_candidates > 1) {
            static long long multiple_local_log = 0;
            if (diag::every(multiple_local_log, 3000))
                diag::log("ROUNDRECOVER", "multiple_local_entries=%d chosen=0x%llx rank=%d",
                          local_candidates, (unsigned long long)LocalPlayer, best_local_rank);
        }
        const uint32_t local_net_id = LocalPlayer
            ? rpm<uint32_t>(LocalPlayer + v100::net_object_id)
            : s_previous_local_id;
        if (!local_net_id) {
            pause_active_visuals();
            esp_wait("local network identity");
            return;
        }
        const bool new_local_identity = LocalPlayer && s_previous_local_id &&
                                        s_previous_local_id != local_net_id;
        if (new_local_identity) {
            ++s_round_generation;
            // A new NetObjectId may represent the same participant after a
            // respawn; object entries are guarded by net id and the durable
            // per-actor names survive this transition.

            s_weapon_cache.clear();
            s_bomb_cache.clear();
            pause_active_visuals();
            s_zero_hp_samples = s_positive_hp_samples = 0;
            diag::log("LIFE", "new local network identity old=%u new=%u generation=%u",
                      s_previous_local_id, local_net_id, s_round_generation);
        }
        if (LocalPlayer) s_previous_local_id = local_net_id;
        const uint64_t current_world = rpm<uint64_t>(camera_reference + v100::player_world);
        // Revalidate the current registry on inferred round/respawn changes
        // and at a light 5 s interval; no full heap search on a healthy round.
        if (LocalPlayer)
            round_checkpoint(local_net_id, current_world, now);
        int current_hp = 0;
        const auto* local_sample=roster_actor(LocalPlayer);
        const bool life_valid = local_sample && local_sample->hp_valid;
        if(life_valid) current_hp=local_sample->hp;
        if (life_valid) {
            s_last_valid_life_ms = now;
            if (current_hp == 0) {
                ++s_zero_hp_samples;
                s_positive_hp_samples = 0;
                // Disable combat on the first zero-HP sample. Two samples
                // are still required to confirm a persistent death state.
                if (s_zero_hp_samples == 1 && s_life == LifeState::Alive)
                    s_life = LifeState::Unknown;
                if (s_zero_hp_samples >= 2 && s_life != LifeState::Dead) {
                    s_life = LifeState::Dead;
                    diag::log("LIFE", "local player died (net=%u); aim paused, ESP spectator enabled", local_net_id);
                }
            } else {
                s_zero_hp_samples = 0;
                ++s_positive_hp_samples;
                if (new_local_identity || s_life != LifeState::Dead ||
                    s_positive_hp_samples >= 2) {
                    if (s_life != LifeState::Alive)
                        diag::log("LIFE", "local player alive (net=%u hp=%d); ESP and aim resumed",
                                  local_net_id, current_hp);
                    s_life = LifeState::Alive;
                }
            }
        } else {
            s_zero_hp_samples = s_positive_hp_samples = 0;
            // A round change may invalidate the previous health object while
            // its last value was zero. Do not permanently preserve Dead when
            // samples have stopped being readable; resume discovery instead.
            if (s_life != LifeState::Unknown && now - s_last_valid_life_ms > 2500) {
                diag::log("ROUNDRECOVER", "health stale for %lldms; clearing life gate",
                          now - s_last_valid_life_ms);
                s_life = LifeState::Unknown;
            }
            static long long last_invalid = 0;
            if (diag::every(last_invalid, 5000))
                diag::log("LIFE", "health unavailable net=%u state=%d", local_net_id, int(s_life));
        }
        // Death/respawn pauses only COMBAT. The ESP continues to follow
        // live objects via the current spectator camera, not stale boxes.
        // A nonlocal spectator anchor must never be passed to the Aimbot.
        if (!live_local_camera && s_life == LifeState::Alive)
            s_life = LifeState::Unknown;
        s_spectator_esp_active = s_life != LifeState::Alive || !live_local_camera;
        if (s_spectator_esp_active) {
            static long long spectator_log = 0;
            if (diag::every(spectator_log, 5000))
                diag::log("SPECTATOR", "ESP running state=%d own_actor=%d camera_reference=0x%llx roster=%zu",
                    int(s_life), LocalPlayer != 0,
                    (unsigned long long)camera_reference, Players.size());
        }

        if (background_only) {
            // No ESP geometry is needed when the overlay is disabled.
            s_enemies.clear(); s_aim_candidates.clear(); s_bomb_candidates.clear();
            return;
        }
        s_esp_stage.store(EspStage::Players, std::memory_order_relaxed);
        static long long object_log = 0;
        const bool log_player_snapshot = diag::every(object_log, 15000);
        const auto* reference_sample=roster_actor(camera_reference);
        Vector3 LocalPosition = reference_sample && reference_sample->position_valid
            ? reference_sample->position : Vector3{};
        int LocalTeam = LocalPlayer ? player::team(LocalPlayer) : s_local_team;
        if (LocalTeam != 1 && LocalTeam != 2) {
            pause_active_visuals();
            esp_wait("local team validation");
            return;
        }
        if (!std::isfinite(LocalPosition.x) ||
            (LocalPosition.x == 0.f && LocalPosition.y == 0.f && LocalPosition.z == 0.f)) {
            pause_active_visuals();
            esp_wait("local transform hierarchy"); return;
        }
        // A team swap can keep the same NetObjectId. Clear the old enemy
        // snapshot without throwing away a structurally valid registry.
        if (LocalPlayer && (s_local_team == 1 || s_local_team == 2) &&
            s_local_team != LocalTeam) {
            const int old_team = s_local_team;
            pause_active_visuals();
            ++s_round_generation;
            s_zero_hp_samples = s_positive_hp_samples = 0;
            diag::log("TEAM", "local team changed %d->%d; invalidated frame and camera generation=%u",
                      old_team, LocalTeam, s_round_generation);
        }
        s_local_player = LocalPlayer;
        const uint32_t new_camera_reference_id = camera_reference == LocalPlayer
            ? local_net_id : rpm<uint32_t>(camera_reference + v100::net_object_id);
        if(s_camera_reference != camera_reference ||
           s_camera_reference_id != new_camera_reference_id) {
            s_last_camera_discovery = 0;
            static long long last_reference_log=0;
            if(diag::every(last_reference_log,1000))
                diag::log("SPECTATOR", "camera ref switched local_live=%d ref=0x%llx id=%u previous=0x%llx",
                    live_local_camera?1:0,(unsigned long long)camera_reference,
                    new_camera_reference_id,(unsigned long long)s_camera_reference);
        }
        s_camera_reference = camera_reference;
        s_camera_reference_id = new_camera_reference_id;
        s_local_pos = LocalPosition;
        s_local_team = LocalTeam;

        int enemies = 0, alive = 0, positioned = 0;
        s_enemies.clear();
        s_aim_candidates.clear();
        s_bomb_candidates.clear();
        // Reuse vector capacity from the previous discovery; no extra reads or
        // change to the live refresh cadence.
        s_enemies.reserve(Players.size());
        s_aim_candidates.reserve(Players.size());
        s_bomb_candidates.reserve(Players.size());
        const float target_scan_distance = (cfg::aim::enabled || cfg::silent::enabled || cfg::trigger::enabled)
            ? std::max({cfg::aim::enabled ? std::clamp(cfg::aim::max_dist,1.f,600.f) : 0.f,
                        cfg::silent::enabled ? std::clamp(cfg::silent::max_dist,1.f,600.f) : 0.f,
                        cfg::trigger::enabled ? std::clamp(cfg::trigger::max_dist,1.f,300.f) : 0.f}) : 0.f;
        const float visual_scan_distance = vision_feature_consumers::visible_range(
            cfg::esp::max_dist, cfg::chams::range, cfg::chams::enabled);
        for (uint64_t object : Players) {
            if (!obj_ptr(object)) continue;
            if (LocalPlayer && object == LocalPlayer) {
                if (log_player_snapshot) {
                    diag::log("PLAYER", "local object=0x%llx id=%u team=%d pos=(%.3f %.3f %.3f)",
                              (unsigned long long)object,
                              rpm<uint32_t>(object + v100::net_object_id), LocalTeam,
                              LocalPosition.x, LocalPosition.y, LocalPosition.z);
                }
                continue;
            }
            const auto* sample=roster_actor(object);
            if(!sample) continue;
            const uint32_t net_id=sample->net_id;
            const int team=sample->team;
            const bool enemy = (team == 1 || team == 2) && team != LocalTeam;
            const bool carrier_candidate = cfg::esp::bomber && (team == 1 || team == 2);
            const bool aim_candidate = aim_candidate_gate::should_collect(
                spectator_esp_policy::enable_combat_candidate(
                    any_target_scan, s_life == LifeState::Alive,
                    LocalPlayer != 0 && live_local_camera), team);
            if (enemy) ++enemies;
            if (!enemy && !carrier_candidate && !aim_candidate && !log_player_snapshot) continue;
            const Vector3 position=sample->position;
            const bool valid_position=sample->position_valid;
            const int health=sample->hp_valid ? sample->hp : 0;
            if (enemy && valid_position) ++positioned;
            if (enemy && valid_position && health > 0) ++alive;
            if (log_player_snapshot) {
                diag::log("PLAYER", "object=0x%llx id=%u team=%d hp=%d pos=(%.3f %.3f %.3f)",
                          (unsigned long long)object, rpm<uint32_t>(object + v100::net_object_id),
                          team, health, position.x, position.y, position.z);
            }
            if (health <= 0 || !valid_position) continue;
            const float distance = calculate_distance(position, LocalPosition);
            if (carrier_candidate) s_bomb_candidates.push_back({object, position, health, distance, net_id, sample->sampled_ms});
            if (aim_candidate && distance <= target_scan_distance)
                s_aim_candidates.push_back({object, position, health, distance, net_id, sample->sampled_ms});
            if (enemy && distance <= visual_scan_distance)
                s_enemies.push_back({object, position, health, distance, net_id, sample->sampled_ms});
        }
        // Inventory and equipped-weapon lookups are remote component walks.
        // Their results arrive asynchronously; the render thread only updates
        // small caches, never traverses an inventory or weapon graph.
        if (s_weapon_pid != proc::pid || s_weapon_lib != proc::lib) {
            s_weapon_cache.clear(); s_bomb_cache.clear();
            s_weapon_next=s_bomb_next=0;
            s_weapon_last_sample=s_bomb_last_sample=0;
            s_weapon_pid=proc::pid; s_weapon_lib=proc::lib;
        }
        auto still_active=[&](const enemy_frame& target) {
            return target.net_id && target.sampled_at_ms &&
                esp_live_policy::fresh(target.sampled_at_ms,now,250);
        };
        EquipmentResult equipment;
        if (equipment_sampler().poll(equipment) && !equipment.stale &&
            equipment.pid==proc::pid && equipment.base==proc::lib &&
            equipment.epoch==memv2::engine().epoch() &&
            equipment.round==s_round_generation) {
            if (cfg::esp::weapon && equipment.weapon_valid) {
                const bool current=std::any_of(s_enemies.begin(),s_enemies.end(),
                    [&](const enemy_frame& a){return a.object==equipment.weapon.object &&
                        a.net_id==equipment.weapon.id && still_active(a);});
                if(current) {
                    auto& entry=s_weapon_cache[equipment.weapon.object];
                    entry.net_id=equipment.weapon.id;
                    entry.weapon_id=equipment.weapon_id;
                    entry.weapon_name=weapon_names::lookup(equipment.weapon_id);
                    entry.read_at=equipment.finished_ms;
                }
            }
            if (cfg::esp::bomber && equipment.bomb_valid) {
                const bool current=std::any_of(s_bomb_candidates.begin(),s_bomb_candidates.end(),
                    [&](const enemy_frame& a){return a.object==equipment.bomb.object &&
                        a.net_id==equipment.bomb.id && still_active(a);});
                if(current) {
                    auto& entry=s_bomb_cache[equipment.bomb.object];
                    entry.net_id=equipment.bomb.id;
                    entry.status=equipment.bomb_state;
                    entry.read_at=equipment.finished_ms;
                }
            }
        }
        for (auto it=s_weapon_cache.begin();it!=s_weapon_cache.end();) {
            const bool current=cfg::esp::weapon &&
                std::any_of(s_enemies.begin(),s_enemies.end(),[&](const enemy_frame& a){
                    return a.object==it->first && a.net_id==it->second.net_id;});
            if(!current) it=s_weapon_cache.erase(it); else ++it;
        }
        for (auto it=s_bomb_cache.begin();it!=s_bomb_cache.end();) {
            const bool current=cfg::esp::bomber &&
                std::any_of(s_bomb_candidates.begin(),s_bomb_candidates.end(),
                    [&](const enemy_frame& a){return a.object==it->first &&
                        a.net_id==it->second.net_id;});
            if(!current) it=s_bomb_cache.erase(it); else ++it;
        }
        EquipmentRequest request;
        request.pid=proc::pid; request.base=proc::lib;
        request.epoch=memv2::engine().epoch(); request.round=s_round_generation;
        if(cfg::esp::weapon && !s_enemies.empty() &&
            now-s_weapon_last_sample>=350) {
            s_weapon_last_sample=now;
            const auto& a=s_enemies[s_weapon_next++%s_enemies.size()];
            request.weapon={a.object,a.net_id};
        }
        if(cfg::esp::bomber && !s_bomb_candidates.empty() &&
            now-s_bomb_last_sample>=180) {
            s_bomb_last_sample=now;
            const auto& a=s_bomb_candidates[s_bomb_next++%s_bomb_candidates.size()];
            request.bomb={a.object,a.net_id};
        }
        if(request.weapon.id || request.bomb.id)
            equipment_sampler().submit(std::move(request));
        s_enemies_count = enemies;
        s_alive_count = alive;
        s_positioned_count = positioned;
        // Keep the round epoch stable across normal roster refreshes. The
        // worker validates net IDs for each actor and will discard a true
        // round change through the existing generation checks.

    } // end full_update

    if (background_only || !s_camera_reference || !s_camera_reference_id) return;
    now = diag::now_ms();
    {
        // Consume camera results independently of the roster refresh cadence.
        CameraResult fresh_cam;
        const bool got_camera=camera_sampler().poll(fresh_cam) && !fresh_cam.stale &&
            esp_live_policy::fresh(fresh_cam.completed_ms, now, 450) &&
            fresh_cam.pid==proc::pid && fresh_cam.base==proc::lib &&
            fresh_cam.epoch==memv2::engine().epoch() &&
            fresh_cam.player==s_camera_reference &&
            fresh_cam.player_id==s_camera_reference_id &&
            fresh_cam.round==s_round_generation;
        const bool fallback_selected=s_selected_camera &&
            (s_selected_view_off<0 || s_selected_proj_off<0);
        const long long camera_period=s_spectator_esp_active ? 400 :
            (fallback_selected ? 80 : (s_selected_camera ? 3000 : 400));
        if(now-s_last_camera_discovery>=camera_period) {
            CameraRequest req;
            req.pid=proc::pid; req.base=proc::lib; req.epoch=memv2::engine().epoch();
            req.player=s_camera_reference; req.player_id=s_camera_reference_id;
            req.round=s_round_generation; req.spectator=s_spectator_esp_active;
            req.fallback_only=fallback_selected && !s_spectator_esp_active;
            req.previous_camera=s_selected_camera;
            req.previous_view_off=s_selected_view_off;
            req.previous_proj_off=s_selected_proj_off;
            req.pivot=cfg::camera::pivot; req.rotation_source=cfg::camera::rotation_source;
            req.eye_height=cfg::camera::eye_height; req.fov=cfg::camera::fov;
            req.aspect=g_sw/std::max(1.f,g_sh);
            if (camera_sampler().submit(std::move(req))) s_last_camera_discovery=now;
        }
        if(got_camera) {
        s_camera_ms.add(static_cast<double>(fresh_cam.worker_ms));
        static long long last_camera_metric=0;
        if(diag::every(last_camera_metric,5000))
            diag::log("ESPASYNC","camera_ms=%lld candidates=%zu ready=1",
                fresh_cam.worker_ms,fresh_cam.cameras.size());
        s_esp_stage.store(EspStage::Camera, std::memory_order_relaxed);
        std::vector<camera_candidate> Cameras=std::move(fresh_cam.cameras);
        if(Cameras.empty()) {
            if(!s_selected_camera) esp_wait("camera worker: no valid matrices");
        } else {
        // ---- Camera scoring ----
        matrix ViewMatrix{}, ProjectionMatrix{};
        uint64_t selected_camera = 0;
        int selected_score = -1, selected_front = 0, selected_onscreen = 0;
        int selected_view_off = -1, selected_proj_off = -1;
        float selected_camera_distance = 1000000.f;
        static long long candidate_log = 0;
        const bool log_candidates = diag::every(candidate_log, 5000);
        for (const auto& Camera : Cameras) {
            int score = 0, front = 0, onscreen = 0;
            const float* view = reinterpret_cast<const float*>(&Camera.view);
            const Vector3 camera_position(
                -(view[0] * view[12] + view[1] * view[13] + view[2] * view[14]),
                -(view[4] * view[12] + view[5] * view[13] + view[6] * view[14]),
                -(view[8] * view[12] + view[9] * view[13] + view[10] * view[14]));
            const float camera_distance = calculate_distance(camera_position, s_local_pos);
            // During spectating the camera is not necessarily near our dead
            // body or a teammate. Proximity is only useful when alive.
            if (!s_spectator_esp_active) {
                if (camera_distance < 2.f) score += 100;
                else if (camera_distance < 10.f) score += 80;
                else if (camera_distance < 30.f) score += 30;
            }
            const float* projection = reinterpret_cast<const float*>(&Camera.projection);
            if (std::fabs(projection[11]) > .5f && std::fabs(projection[15]) < .1f) score += 30;
            const bool is_native = Camera.view_off >= 0 &&
                std::find(fresh_cam.natives.begin(),fresh_cam.natives.end(),Camera.address)!=
                fresh_cam.natives.end();
            const bool is_main_chain = fresh_cam.main_native && Camera.address == fresh_cam.main_native;
            if (is_native && (s_spectator_esp_active || camera_distance < 6.f)) score += 60;
            if (is_main_chain) score += 120;
            if (Camera.view_off < 0) score -= 40;
            for (const auto& Enemy : s_enemies) {
                Vector3 Head(Enemy.position.x, Enemy.position.y + 1.67f, Enemy.position.z);
                ImVec2 screen_head, screen_foot;
                if (!world_to_screen(Head, Camera.view, Camera.projection, screen_head) ||
                    !world_to_screen(Enemy.position, Camera.view, Camera.projection, screen_foot)) continue;
                if (!std::isfinite(screen_head.x) || !std::isfinite(screen_head.y) ||
                    !std::isfinite(screen_foot.x) || !std::isfinite(screen_foot.y)) continue;
                ++front;
                ++score;
                const bool head_inside = screen_head.x >= -g_sw * .25f && screen_head.x <= g_sw * 1.25f &&
                                         screen_head.y >= -g_sh * .25f && screen_head.y <= g_sh * 1.25f;
                const bool foot_inside = screen_foot.x >= -g_sw * .25f && screen_foot.x <= g_sw * 1.25f &&
                                         screen_foot.y >= -g_sh * .25f && screen_foot.y <= g_sh * 1.25f;
                const float body_height = std::fabs(screen_foot.y - screen_head.y);
                if (head_inside && foot_inside) { ++onscreen; score += 6; }
                if (body_height >= 2.f && body_height <= g_sh * 1.5f) score += 3;
            }
            if (score > selected_score || (score == selected_score && Camera.address == g_camera)) {
                selected_score = score;
                selected_front = front;
                selected_onscreen = onscreen;
                selected_camera_distance = camera_distance;
                selected_camera = Camera.address;
                selected_view_off = Camera.view_off;
                selected_proj_off = Camera.proj_off;
                ViewMatrix = Camera.view;
                ProjectionMatrix = Camera.projection;
            }
            if (log_candidates)
                diag::log("CAMERA", "candidate=0x%llx score=%d front=%d onscreen=%d localDistance=%.2f proj=(%.3f %.3f)",
                          (unsigned long long)Camera.address, score, front, onscreen, camera_distance,
                          Camera.projection.m11, Camera.projection.m22);
        }
        const bool selected_is_main = selected_camera && fresh_cam.main_native &&
            selected_camera == fresh_cam.main_native;
        if (!selected_camera || !esp_bootstrap_policy::camera_usable(
            s_spectator_esp_active, selected_is_main,
            selected_camera_distance, selected_onscreen)) {
            static long long last_camera_gate_log=0;
            if(diag::every(last_camera_gate_log,3000))
                diag::log("ESPBOOT", "camera rejected main=%d distance=%.2f projected=%d spectator=%d",
                    selected_is_main?1:0, selected_camera_distance,
                    selected_onscreen, s_spectator_esp_active?1:0);
            g_camera = 0;
            esp_wait("camera candidates do not project players");
            return;
        }
        {
            static long long source_log = 0;
            const bool native_selected =
                std::find(fresh_cam.natives.begin(), fresh_cam.natives.end(), selected_camera)!=
                fresh_cam.natives.end();
            if (diag::every(source_log, 5000))
                diag::log("CAMERA", "known native cameras=%zu selected is native=%d",
                          fresh_cam.natives.size(), native_selected ? 1 : 0);
        }
        if (g_camera != selected_camera) {
            diag::log("CAMERA", "selected=0x%llx score=%d front=%d onscreen=%d localDistance=%.2f candidates=%zu",
                      (unsigned long long)selected_camera, selected_score, selected_front,
                      selected_onscreen, selected_camera_distance, Cameras.size());
        }
        g_camera = selected_camera;
        s_selected_camera = selected_camera;
        s_selected_view_off = selected_view_off;
        s_selected_proj_off = selected_proj_off;
        s_view = ViewMatrix;
        s_proj = ProjectionMatrix;
        s_camera_read_failures = 0;
        s_camera_source = selected_view_off >= 0 && selected_proj_off >= 0 ? 1 : 2;
        s_camera_fresh_ms = now;
        ++s_camera_sample_id;
        } // valid camera candidates
        } // completed camera worker result
    } // camera scheduling / result consumption

    // ---- Lightweight per-frame: re-read positions and camera matrix ----
    s_esp_stage.store(EspStage::LiveRead, std::memory_order_relaxed);
    if (!s_camera_reference || !s_selected_camera ||
        (s_enemies.empty() && s_bomb_candidates.empty() && s_aim_candidates.empty())) return;

    // Render every frame, but acquire remote data only on scheduled windows.
    // The worker publishes identity/epoch-stamped snapshots reused between
    // submissions. Actor and camera cadences never change with RAM headroom.
    const bool need_live_fast = vision_feature_consumers::needs_fast_snapshots(
        (cfg::aim::enabled || cfg::silent::enabled || cfg::trigger::enabled), cfg::chams::enabled);
    const bool do_read = frame_cadence.due(now, need_live_fast);
    // Camera matrices are cheaper than bone/actor decoding; acquire them
    // independently. Each asynchronous pipeline is bounded to one job.
    const bool do_camera_read = camera_cadence.due_interval(
        now, frame_snapshot_policy::camera_interval());
    static long long last_snapshot_metrics = 0;
    static unsigned sample_windows = 0, reused_frames = 0;
    if (do_read) ++sample_windows;
    else ++reused_frames;
    if (diag::every(last_snapshot_metrics, 5000)) {
        diag::log("SNAPSHOT", "sample_windows=%u reused_frames=%u interval_ms=%lld camera_interval_ms=%lld aim=%d",
                  sample_windows, reused_frames,
                  frame_snapshot_policy::interval(need_live_fast),
                  frame_snapshot_policy::camera_interval(), int(cfg::aim::enabled));
        sample_windows = reused_frames = 0;
    }

    int projected = 0;
    int geometry_candidates = 0;
    int projection_rejected = 0;
    int nonfinite_projection = 0;
    int invalid_2d_box = 0;
    int outside_viewport = 0;
    matrix ViewMatrix = s_view, ProjectionMatrix = s_proj;

    // Consume completed asynchronous samples every draw frame. The remote
    // acquisition cadence remains separately bounded below.
    {
        EspReadResult live;
        if (esp_sampler().poll(live) && !live.stale &&
            live.pid == proc::pid && live.base == proc::lib &&
            live.epoch == memv2::engine().epoch() &&
            live.round == s_round_generation) {
            s_live_ms.add(live.worker_ms);
            static long long last_esp_optimization_log = 0;
            if (diag::every(last_esp_optimization_log, 5000))
                diag::log("ESPOPT", "stats_reads=%zu valid_hp=%zu live_worker_ms=%.2f avg_ms=%.2f",
                          live.stats_reads, live.valid_health,
                          live.worker_ms, s_live_ms.average());
            now = diag::now_ms();
            if (live.local_changed) {
                pause_active_visuals();
                s_last_discovery = 0;
                return;
            }
            // Camera-reference position is sampled by the same worker, so
            // fast geometry distances do not depend on a 100ms local cache.
            for (const auto& actor : live.actors)
                if (actor.object == s_camera_reference &&
                    actor.expected_id == s_camera_reference_id &&
                    actor.identity_valid && actor.position_valid)
                    s_local_pos = actor.position;
            long long newest_live_sample_ms = 0;
            for (const auto& actor : live.actors)
                if (actor.identity_valid && actor.position_valid && actor.sample_ms > newest_live_sample_ms)
                    newest_live_sample_ms = actor.sample_ms;
            if (newest_live_sample_ms > 0) {
                s_live_geometry_ms = newest_live_sample_ms;
                s_last_live_ready_ms = newest_live_sample_ms;
            }
            bool identity_changed = false;
            const bool live_worker_pending = s_last_live_submit_ms > s_last_live_ready_ms || esp_sampler().busy();
            auto refresh_list = [&](std::vector<enemy_frame>& list) {
                list.erase(std::remove_if(list.begin(), list.end(), [&](enemy_frame& actor) {
                    const auto found = std::find_if(live.actors.begin(), live.actors.end(),
                        [&](const EspActorSample& v) { return v.object == actor.object; });
                    if (found == live.actors.end()) {
                        // A slow worker must not immediately evaporate a still-valid actor.
                        return !esp_live_policy::presentation_drawable(actor.sampled_at_ms, now,
                                                                       live_worker_pending || s_spectator_esp_active);
                    }
                    if (!found->identity_valid || found->net_id != actor.net_id) {
                        identity_changed = true;
                        s_weapon_cache.erase(actor.object);
                        s_bomb_cache.erase(actor.object);
                        return true;
                    }
                    if (found->health_valid && found->health <= 0) return true;
                    if (!found->health_valid || !found->position_valid) {
                        // Do not refresh its age after an invalid read.
                        return !esp_live_policy::presentation_drawable(actor.sampled_at_ms, now,
                                                                       live_worker_pending || s_spectator_esp_active);
                    }
                    actor.health = found->health;
                    actor.position = found->position;
                    actor.distance = calculate_distance(found->position, s_local_pos);
                    actor.sampled_at_ms = found->sample_ms;
                    return !std::isfinite(actor.distance);
                }), list.end());
            };
            refresh_list(s_enemies);
            refresh_list(s_aim_candidates);
            refresh_list(s_bomb_candidates);
            if (identity_changed) {
                s_last_discovery = 0;
                static long long last_bad_id_log = 0;
                if (diag::every(last_bad_id_log, 3000))
                    diag::log("MEMV2", "ESP recycled player rejected; next roster refresh requested");
            }
        }
        // The old guard required s_local_player even while spectating.
        // When the game removes that actor, the 25ms geometry worker stopped,
        // all ESP samples expired after 220ms, and boxes vanished until the
        // next roster refresh. A verified spectator anchor is enough for
        // READ-ONLY sampling; it is never treated as the local player.
        if (do_read) {
        const uint64_t live_owner=(!s_spectator_esp_active &&
            s_local_player==s_camera_reference) ? s_local_player : 0;
        const auto live_plan = spectator_esp_policy::live_refresh_plan(
            live_owner, s_previous_local_id,
            s_camera_reference, s_camera_reference_id,
            s_spectator_esp_active);
        if (live_plan.enabled) {
            EspReadRequest job;
            job.pid = proc::pid;
            job.base = proc::lib;
            job.epoch = memv2::engine().epoch();
            job.round = s_round_generation;
            job.local = live_plan.local_to_verify;
            job.local_id = live_plan.local_id_to_verify;
            job.layout = s_roster_layout;
            static uint64_t stats_epoch = 0, stats_class = 0;
            static long long last_stats_probe = 0;
            if (stats_epoch != job.epoch || now - last_stats_probe >= 2000) {
                last_stats_probe = now;
                stats_epoch = job.epoch;
                stats_class = class_at(v100::stats_typeinfo);
            }
            job.stats_class = stats_class;
            auto add_actor = [&](const enemy_frame& actor) {
                for (const auto& existing : job.actors)
                    if (existing.object == actor.object) return;
                if (job.actors.size() >= 16) return;
                EspActorRequest item;
                item.object = actor.object;
                item.net_id = actor.net_id;
                const auto found = s_roster_cache.find(actor.object);
                if (found != s_roster_cache.end() && found->second.net_id==actor.net_id) {
                    for (size_t i=0;i<found->second.transform_count;i++)
                        item.transform_objects[item.transform_count++]=found->second.transforms[i];
                }
                job.actors.push_back(item);
            };
            if (s_camera_reference && s_camera_reference_id) {
                enemy_frame reference{};
                reference.object = s_camera_reference;
                reference.net_id = s_camera_reference_id;
                add_actor(reference);
            }
            for (const auto& a : s_enemies) add_actor(a);
            for (const auto& a : s_aim_candidates) add_actor(a);
            for (const auto& a : s_bomb_candidates) add_actor(a);
            if (!job.actors.empty()) {
                // Log only occasionally; the actual worker still verifies each
                // actor's network identity and the memory-engine session.
                if (!live_plan.local_to_verify) {
                    static long long last_spectator_sample_log=0;
                    if (diag::every(last_spectator_sample_log, 5000))
                        diag::log("ESPASYNC",
                            "spectator live sampler active ref=0x%llx actors=%zu (no local ownership)",
                            (unsigned long long)s_camera_reference, job.actors.size());
                }
                if (!esp_sampler().busy() && esp_sampler().submit(std::move(job)))
                    s_last_live_submit_ms = now;
            }
        }

        } // scheduled remote acquisition
    } // completed-sample consumption
    // Poll previously sampled matrices without waiting for remote memory.
    // The worker is bounded and publishes only the newest result.
    CameraMatrixResult camera_sample;
    if (camera_matrix_sampler().poll(camera_sample)) {
        const auto& request = camera_sample.request;
        if (request.pid == proc::pid && request.base == proc::lib &&
            request.epoch == memv2::engine().epoch() &&
            request.address == s_selected_camera &&
            request.view_off == s_selected_view_off &&
            request.proj_off == s_selected_proj_off) {
            if (camera_sample.valid) {
                s_view = camera_sample.view;
                s_proj = camera_sample.projection;
                s_camera_read_failures = 0;
                s_camera_source = 1;
                s_camera_fresh_ms = camera_sample.sampled_ms;
                ++s_camera_sample_id;
            } else {
                s_camera_source = 3;
                ++s_camera_read_failures;
            }
        }
    }
    if (do_camera_read && !camera_matrix_sampler().busy() && s_selected_camera &&
        s_selected_view_off >= 0 && s_selected_proj_off >= 0) {
        CameraMatrixRequest request;
        request.pid = proc::pid;
        request.base = proc::lib;
        request.epoch = memv2::engine().epoch();
        request.address = s_selected_camera;
        request.view_off = s_selected_view_off;
        request.proj_off = s_selected_proj_off;
        request.submitted_ms = now;
        camera_matrix_sampler().submit(request);
    }
    if (camera_matrix_sampler().busy() && s_selected_camera &&
        s_camera_fresh_ms > 0 && now - s_camera_fresh_ms > 500) {
        static long long last_slow_camera_log = 0;
        if (diag::every(last_slow_camera_log, 5000))
            diag::log("CAMASYNC", "camera worker delayed age_ms=%lld; rendering remains nonblocking",
                      now - s_camera_fresh_ms);
    }
    if (s_camera_read_failures >= 4 &&
        s_selected_view_off >= 0 && s_selected_proj_off >= 0) {
        s_selected_camera = 0;
        g_camera = 0;
        s_camera_source = 0;
        s_camera_fresh_ms = 0;
        s_camera_sample_id = 0;
        s_last_camera_discovery = 0;
        s_camera_read_failures = 0;
        static long long camera_stale_log = 0;
        if (diag::every(camera_stale_log, 3000))
            diag::log("CAMERA", "async native camera read failed; refreshing candidate");
        return;
    }


    // Rig sampling follows AL's measured work budget at all RAM levels.
    // Session/identity and pose lifetime checks remain unchanged.
    const bool rig_feature_active = vision_feature_consumers::needs_rig(
        cfg::esp::skeleton, cfg::esp::box_3d, cfg::chams::enabled,
        (cfg::aim::enabled || cfg::silent::enabled || cfg::trigger::enabled), visuals::gameplay_paused());
    // Never substitute synthetic skeletons for unavailable or stale bones.
    if (rig_feature_active) {
        std::vector<enemy_frame> rig_actors;
        auto add_rig_actor=[&](const enemy_frame& actor) {
            if(actor.health<=0 || !actor.net_id) return;
            if(std::none_of(rig_actors.begin(),rig_actors.end(),[&](const enemy_frame& a){
                return a.object==actor.object && a.net_id==actor.net_id;
            })) rig_actors.push_back(actor);
        };
        if((cfg::aim::enabled || cfg::silent::enabled || cfg::trigger::enabled) && !visuals::gameplay_paused()) {
            for(const auto& actor:s_aim_candidates) {
                const auto known=s_roster_cache.find(actor.object);
                if(known!=s_roster_cache.end() && known->second.net_id==actor.net_id &&
                   (s_local_team==1 || s_local_team==2) &&
                   (known->second.team==1 || known->second.team==2) && known->second.team!=s_local_team)
                    add_rig_actor(actor);
            }
        }
        if(cfg::esp::skeleton || cfg::esp::box_3d || cfg::chams::enabled)
            for(const auto& actor:s_enemies) add_rig_actor(actor);
        // Stable order is required for the round-robin cursor: the discovery
        // worker can return the same entities in different vector orders.
        std::sort(rig_actors.begin(),rig_actors.end(),
                  [](const enemy_frame& a,const enemy_frame& b) {
                      return a.net_id==b.net_id ? a.object<b.object : a.net_id<b.net_id;
                  });
        s_rig_actor_count=rig_actors.size();
        RigBatchResult batch;
        if(rig_sampler().poll(batch) && batch.count &&
           batch.items[0].req.generation==s_rig_generation &&
           batch.items[0].req.round==s_round_generation) {
            s_rig_interval=rig_load_policy::interval_after_work(batch.work_ms);
            s_rig_cursor=batch.start;
            s_rig_throughput.observe(batch.requested_count,batch.count);
            static long long last_batch_log=0;
            static unsigned long long batch_count=0,pose_count=0,valid_count=0;
            static unsigned long long far_refreshed=0,far_moving=0;
            static long long total_ms=0,peak_ms=0;
            ++batch_count; pose_count+=batch.count;
            total_ms+=batch.work_ms; peak_ms=std::max(peak_ms,batch.work_ms);
            for(size_t i=0;i<batch.count;++i) {
                auto& rig=batch.items[i];
                if(rig.req.pid!=proc::pid || rig.req.base!=proc::lib ||
                   rig.req.epoch!=memv2::engine().epoch()) continue;
                if(rig.valid) {
                    ++valid_count;
                    const auto previous=s_rigs.find(rig.req.object);
                    const auto live_actor=std::find_if(rig_actors.begin(),rig_actors.end(),
                        [&](const enemy_frame& a){ return a.object==rig.req.object && a.net_id==rig.req.id; });
                    if(live_actor!=rig_actors.end() && live_actor->distance>=50.f &&
                       previous!=s_rigs.end() && previous->second.req.id==rig.req.id &&
                       rig.pose.sampled_ms>previous->second.pose.sampled_ms) {
                        ++far_refreshed;
                        if(rig_motion_diagnostic::changed(previous->second.pose,previous->second.req.root,
                                                          rig.pose,rig.req.root)) ++far_moving;
                    }
                    if(previous!=s_rigs.end() && previous->second.req.id==rig.req.id &&
                       previous->second.req.epoch==rig.req.epoch &&
                       previous->second.req.round==rig.req.round &&
                       rig_render_policy::fresh(previous->second.pose.sampled_ms,
                                                diag::now_ms(),rig_actors.size(),s_rig_interval,
                                                s_rig_throughput.actors_per_batch)) {
                        s_rig_transitions[rig.req.object]={previous->second.pose,
                            previous->second.req.root,diag::now_ms()};
                    } else {
                        s_rig_transitions.erase(rig.req.object);
                    }
                    s_rigs[rig.req.object]=std::move(rig);
                } else {
                    const auto previous=s_rigs.find(rig.req.object);
                    if(previous!=s_rigs.end() && (rig.identity_lost || previous->second.req.id!=rig.req.id ||
                       !rig_render_policy::fresh(previous->second.pose.sampled_ms,
                                                 diag::now_ms(),rig_actors.size(),s_rig_interval,
                                                s_rig_throughput.actors_per_batch))) {
                        s_rig_transitions.erase(rig.req.object);
                        s_rigs.erase(previous);
                    }
                }
            }
            const auto log_now=diag::now_ms();
            if(!last_batch_log) last_batch_log=log_now;
            if(log_now-last_batch_log>=5000) {
                diag::log("RIGPERF","batches=%llu poses=%llu valid=%llu work_avg_ms=%.2f peak_ms=%lld interval_ms=%lld completed_per_batch=%zu elapsed_ms=%lld",
                    batch_count,pose_count,valid_count,double(total_ms)/double(batch_count),
                    peak_ms,s_rig_interval,s_rig_throughput.actors_per_batch,log_now-last_batch_log);
                diag::log("RIGFAR", "far_pose_samples=%llu motion_samples=%llu static_samples=%llu source=verified-bones",
                    far_refreshed,far_moving,far_refreshed-far_moving);
                last_batch_log=log_now; batch_count=pose_count=valid_count=0;
                far_refreshed=far_moving=0; total_ms=peak_ms=0;
            }
        }
        now=diag::now_ms();
        for(auto it=s_rigs.begin();it!=s_rigs.end();) {
            const auto actor=std::find_if(rig_actors.begin(),rig_actors.end(),[&](const enemy_frame& a) {
                return a.object==it->first && a.net_id==it->second.req.id && a.health>0;
            });
            if(actor==rig_actors.end() || !rig_render_policy::fresh(it->second.pose.sampled_ms,
                                                                   now,rig_actors.size(),s_rig_interval,
                                                                   s_rig_throughput.actors_per_batch)) {
                s_rig_transitions.erase(it->first);
                it=s_rigs.erase(it);
            } else ++it;
        }
        if(!rig_actors.empty() && rig_render_policy::submit_due(s_rig_submit,now,s_rig_interval) && !rig_sampler().busy()) {
            RigBatchRequest job;
            job.start=s_rig_cursor % rig_actors.size();
            const auto epoch=memv2::engine().epoch();
            for(size_t i=0;i<rig_actors.size() && job.count<rig_load_policy::kMaximumActorsPerBatch;++i) {
                const auto& a=rig_actors[(job.start+i)%rig_actors.size()];
                if(a.health<=0 || !esp_live_policy::fresh(a.sampled_at_ms,now,220)) continue;
                job.cursor_after[job.count]=job.start+i+1;
                job.items[job.count++]={proc::pid,proc::lib,epoch,s_rig_generation,
                    s_round_generation,a.object,a.net_id,a.position,s_roster_layout};
            }
            if(job.count && rig_sampler().submit(std::move(job))) s_rig_submit=now;
        }
    } else if(!s_rigs.empty() || s_rig_submit) {
        ++s_rig_generation; s_rigs.clear(); s_rig_transitions.clear();
        s_rig_submit=0; s_rig_actor_count=0; s_rig_throughput.reset();
    }

    // Keep the last validated camera for a bounded grace period while async
    // reacquisition runs; do not blank the entire ESP on a short camera stall.
    const bool camera_recent = esp_live_policy::fresh(s_camera_fresh_ms, now,
            esp_live_policy::kCameraMaxAgeMs);
    if (!camera_recent) {
        s_last_camera_discovery = 0;
        if (!(s_spectator_esp_active && s_camera_read_failures==0 &&
              esp_live_policy::spectator_frame_usable(
                  s_camera_fresh_ms,s_live_geometry_ms,now)) &&
            !esp_live_policy::camera_drawable(s_camera_fresh_ms, now, s_spectator_esp_active)) {
            if (s_selected_camera &&
                (s_selected_view_off<0 || s_selected_proj_off<0) &&
                s_camera_fresh_ms && now-s_camera_fresh_ms>1500) {
                s_selected_camera=0; g_camera=0;
                s_camera_fresh_ms=0; s_last_camera_discovery=0;
                static long long last_reset=0;
                if(diag::every(last_reset,3000))
                    diag::log("CAMERA", "stale transform camera invalidated; async reacquisition");
            }
            return;
        }
    }
    // Camera and actor positions must represent nearly the same instant.
    if (s_live_geometry_ms && !esp_live_policy::synchronized_samples(
            s_camera_fresh_ms, s_live_geometry_ms,
            s_spectator_esp_active ? esp_live_policy::kSpectatorSyncToleranceMs
                                   : esp_live_policy::kSyncToleranceMs)) {
        if (s_spectator_esp_active && esp_live_policy::spectator_frame_usable(
                s_camera_fresh_ms,s_live_geometry_ms,now)) {
            // Read-only spectator ESP: bounded camera/actor skew is preferable
            // to a blank frame during short asynchronous worker stalls.
        } else if (esp_live_policy::presentation_pair_recent(
                       s_camera_fresh_ms, s_live_geometry_ms, now)) {
            // Both samples are still individually fresh, and the renderer
            // can reproject them without dropping a whole display frame.
            // Reject older mismatched pairs as before.
        }
        // Do not blank a frame merely due to camera/actor sample skew.
        // Render-only per-sample freshness is enforced before each actor.
    }
    ViewMatrix = s_view;
    ProjectionMatrix = s_proj;

    // This pass keeps live samples, aim candidates and camera state current.
    // Only the expensive draw geometry is omitted on GPU-throttled frames.
    if (!render_overlay) return;

    static long long path_log = 0;
    if (diag::every(path_log, 5000)) {
        const auto cam = visuals::camera_telemetry();
        const char* source = cam.source == 1 ? "direct matrix" :
                             cam.source == 2 ? "transform fallback" :
                             cam.source == 3 ? "stale/cached" : "unavailable";
        diag::log("CAMERA", "projecting camera=0x%llx source=%s age_ms=%lld sample=%llu",
                  (unsigned long long)s_selected_camera, source, cam.age_ms,
                  (unsigned long long)cam.sample_id);
    }

    // Target line
    ImVec2 best_line_end{};
    ImVec2 best_line_offset{};
    float best_line_dist = 1e30f;
    bool have_line_target = false;
    const ImVec2 crosshair(g_sw * .5f, g_sh * .5f);
    const float half_fov = std::clamp(cfg::aim::fov, 1.f, 85.f);
    const float proj_scale = ProjectionMatrix.m22;
    float line_radius = (g_sh * .5f) * std::tan(half_fov * .01745329252f) * proj_scale;
    if (!std::isfinite(line_radius) || line_radius < 4.f) line_radius = 0.f;

    // ===== Per-enemy ESP rendering (ported from Wolsaw) =====
    s_esp_stage.store(EspStage::Rendering, std::memory_order_relaxed);
    ImDrawList* esp_dl = ImGui::GetBackgroundDrawList();
    const ImVec4& box_base = cfg::esp::box_col;
    const float max_esp_dist = cfg::esp::max_dist > 1.f ? cfg::esp::max_dist : 300.f;
    const bool draw_2d = cfg::esp::box || cfg::esp::health || cfg::esp::weapon ||
        cfg::esp::distance || cfg::esp::target_line || cfg::esp::snapline ||
        cfg::esp::headdot || cfg::esp::target_highlight;
    int reference_arrows=0, reference_boxes3d=0, reference_segments=0, reference_joints=0;
    const bool sample_worker_pending = s_last_live_submit_ms > s_last_live_ready_ms ||
                                       esp_sampler().busy();
    // Selection is based on live camera projection, never a guessed target ID.
    uint64_t highlighted_player = 0;
    if (cfg::esp::target_highlight) {
        float best_distance_sq = std::numeric_limits<float>::infinity();
        for (const auto& candidate : s_enemies) {
            if (candidate.health <= 0 || !std::isfinite(candidate.distance) ||
                candidate.distance < 0.f || candidate.distance > max_esp_dist ||
                !esp_live_policy::presentation_drawable(candidate.sampled_at_ms, now,
                    sample_worker_pending || s_spectator_esp_active)) continue;
            ImVec2 head{};
            if (!world_to_screen(candidate.position + Vector3(0.f,1.67f,0.f),
                                 ViewMatrix, ProjectionMatrix, head) ||
                head.x < 0.f || head.x > g_sw || head.y < 0.f || head.y > g_sh) continue;
            const float dx = head.x - g_sw * .5f, dy = head.y - g_sh * .5f;
            const float r2 = dx*dx + dy*dy;
            if (r2 < best_distance_sq && (line_radius <= 0.f || r2 <= line_radius*line_radius)) {
                best_distance_sq = r2;
                highlighted_player = candidate.object;
            }
        }
    }
    // AL reference: draw the actual world-to-screen projection every frame.
    // Screen-space easing introduced visible lag between actor and ESP box.
    for (const auto& Enemy : s_enemies) {
        // Cache and renderer must agree: a snapshot held for an in-flight
        // worker is also drawable during that same bounded grace period.
        if (!esp_live_policy::presentation_drawable(
                Enemy.sampled_at_ms, now,
                sample_worker_pending || s_spectator_esp_active)) continue;
        const uint64_t Player = Enemy.object;
        const int Health = Enemy.health;
        if (Health <= 0) continue;
        const float Distance = Enemy.distance;
        if (!std::isfinite(Distance) || Distance < 0.f) continue;
        const Vector3 PlayerPosition = Enemy.position;

        // The S off-screen marker uses only the validated AL camera and actor
        // snapshot. It cannot accidentally consume another session's geometry.
        if (cfg::esp::offscreen) {
            esp_reference_geometry::Arrow arrow{};
            const Vector3 center=PlayerPosition+Vector3(0.f,.85f,0.f);
            if (esp_reference_geometry::offscreen(center,ViewMatrix,ProjectionMatrix,
                    float(g_sw),float(g_sh),cfg::esp::arrow_radius,arrow)) {
                const auto& color=cfg::esp::arrow_col;
                const ImU32 ink=IM_COL32(int(color.x*255),int(color.y*255),
                    int(color.z*255),int(color.w*cfg::esp_style::opacity*255));
                esp_dl->AddTriangle(ImVec2(arrow.tip.x,arrow.tip.y),
                    ImVec2(arrow.left.x,arrow.left.y),ImVec2(arrow.right.x,arrow.right.y),
                    IM_COL32(0,0,0,esp_box_geometry::scaled_alpha(180,cfg::esp_style::opacity)),2.f);
                esp_dl->AddTriangleFilled(ImVec2(arrow.tip.x,arrow.tip.y),
                    ImVec2(arrow.left.x,arrow.left.y),ImVec2(arrow.right.x,arrow.right.y),ink);
                ++reference_arrows;
            }
        }

        // S-style near-plane and viewport clipping. Wolsaw's regular 2D
        // overlays remain unchanged. Never invent a skeleton when the AL rig
        // worker has no fresh, matching entity-ID/round/epoch sample.
        if (cfg::esp::skeleton || cfg::esp::box_3d) {
            const auto it=s_rigs.find(Player);
            if(it!=s_rigs.end() && it->second.req.id==Enemy.net_id &&
               it->second.req.epoch==memv2::engine().epoch() &&
               it->second.req.round==s_round_generation &&
               rig_render_policy::fresh(it->second.pose.sampled_ms,now,s_rig_actor_count,s_rig_interval,
                                             s_rig_throughput.actors_per_batch) &&
               esp_live_policy::camera_drawable(s_camera_fresh_ms,now,s_spectator_esp_active)) {
                const auto blend=s_rig_transitions.find(Player);
                const bool have_blend=blend!=s_rig_transitions.end();
                const auto pose=rig_visual_policy::display_pose(
                    it->second.pose,it->second.req.root,PlayerPosition,
                    have_blend ? &blend->second.previous : nullptr,
                    have_blend ? blend->second.previous_root : Vector3{},
                    have_blend ? blend->second.started_ms : 0,now);
                const auto draw_projected_segment=[&](const esp_reference_geometry::Segment& seg,
                                                       ImU32 color,float width) {
                    const ImVec2 p(seg.a.x,seg.a.y),q(seg.b.x,seg.b.y);
                    if (!low_detail)
                        esp_dl->AddLine(p,q,IM_COL32(0,0,0,
                            esp_box_geometry::scaled_alpha(150,cfg::esp_style::opacity)),width+1.6f);
                    esp_dl->AddLine(p,q,color,width);
                    ++reference_segments;
                };
                const auto draw_world_segment=[&](const Vector3& a, const Vector3& b,
                                                  ImU32 color, float width) {
                    esp_reference_geometry::Segment seg{};
                    if (!esp_reference_geometry::segment(a,b,ViewMatrix,ProjectionMatrix,
                            float(g_sw),float(g_sh),seg)) return;
                    draw_projected_segment(seg,color,width);
                };
                if(cfg::esp::box_3d) {
                    std::array<Vector3,8> corners{};
                    if(esp_reference_geometry::oriented_box(pose,corners)) {
                        ++reference_boxes3d;
                        const auto& c=cfg::esp::box_3d_col;
                        const ImU32 ink=IM_COL32(int(c.x*255),int(c.y*255),
                            int(c.z*255),int(c.w*cfg::esp_style::opacity*255));
                        for(const auto& edge:esp_reference_geometry::kBoxEdges)
                            draw_world_segment(corners[edge.a],corners[edge.b],
                                               ink,cfg::esp::box_3d_width);
                    }
                }
                if(cfg::esp::skeleton) {
                    const auto& c=cfg::esp::skeleton_col;
                    const ImU32 ink=IM_COL32(int(c.x*255),int(c.y*255),
                        int(c.z*255),int(c.w*cfg::esp_style::opacity*255));
                    const auto eye=esp_reference_geometry::prepare_linked_rig(pose,ViewMatrix);
                    for (const auto link:rig_snapshot::links) {
                        if (!rig_snapshot::link_valid(pose,link) ||
                            !eye.valid[link.a] || !eye.valid[link.b]) continue;
                        esp_reference_geometry::Segment seg{};
                        if (esp_reference_geometry::segment_eye(eye.eye[link.a],eye.eye[link.b],
                                ProjectionMatrix,float(g_sw),float(g_sh),seg) &&
                            s_skeleton_lines.size() < kMaxSkeletonSegments) {
                            s_skeleton_lines.push_back({ImVec2(seg.a.x,seg.a.y),
                                ImVec2(seg.b.x,seg.b.y),ink,1.4f,!low_detail});
                            ++reference_segments;
                        }
                    }
                    // Head outline is geometry, not a filled head-dot.
                    // Keep it deferred so Chams GPU/fallback cannot cover it.
                    if (pose.valid[10] && pose.valid[9] &&
                        s_skeleton_heads.size() < kMaxSkeletonHeads) {
                        ImVec2 head{}, neck{};
                        if (world_to_screen(pose.points[10], ViewMatrix, ProjectionMatrix, head) &&
                            world_to_screen(pose.points[9], ViewMatrix, ProjectionMatrix, neck) &&
                            head.x >= 0.f && head.x <= g_sw && head.y >= 0.f && head.y <= g_sh) {
                            const auto circle = skeleton_head_ring::outline(
                                head.x, head.y, neck.x, neck.y, g_sw, g_sh);
                            if (circle.valid)
                                s_skeleton_heads.push_back({head, ink, circle.radius, !low_detail});
                        }
                    }
                    if(cfg::esp::skeleton_joints) {
                        const auto& jc=cfg::esp::joint_col;
                        const ImU32 joint_ink=IM_COL32(int(jc.x*255),int(jc.y*255),
                            int(jc.z*255),int(jc.w*cfg::esp_style::opacity*255));
                        std::array<bool,rig_snapshot::kBoneCount> linked{};
                        for(auto link:rig_snapshot::links)
                            if(rig_snapshot::link_valid(pose,link))
                                linked[link.a]=linked[link.b]=true;
                        const float radius=std::clamp(cfg::esp::joint_radius,1.f,6.f);
                        for(int id=0;id<rig_snapshot::kBoneCount;++id) if(linked[id]) {
                            ImVec2 pt{};
                            if(!world_to_screen(pose.points[id],ViewMatrix,ProjectionMatrix,pt) ||
                               pt.x<0.f||pt.x>g_sw||pt.y<0.f||pt.y>g_sh) continue;
                            if (s_skeleton_joints.size() < kMaxSkeletonJoints) {
                                s_skeleton_joints.push_back({pt,joint_ink,radius,!low_detail});
                                ++reference_joints;
                            }
                        }
                    }
                }
            }
        }

        // Three-dimensional cone around the head, projected by the current
        // validated camera. Skip incomplete projections instead of inventing XY.
        if (cfg::esp::china_hat) {
            constexpr int kSides = 12;
            constexpr float kTau = 6.283185307179586f;
            const Vector3 base = PlayerPosition + Vector3(0.f, 1.69f, 0.f);
            ImVec2 tip{};
            if (world_to_screen(base + Vector3(0.f,.27f,0.f),
                                ViewMatrix, ProjectionMatrix, tip)) {
                std::array<ImVec2,kSides> rim{};
                bool rim_valid = true;
                const float radius = std::clamp(cfg::esp::hat_radius, .18f, .46f);
                for (int i=0; i<kSides; ++i) {
                    const float angle = kTau * float(i) / float(kSides);
                    const Vector3 point = base + Vector3(
                        radius*std::cos(angle),0.f,radius*std::sin(angle));
                    if (!world_to_screen(point,ViewMatrix,ProjectionMatrix,rim[i])) {
                        rim_valid = false;
                        break;
                    }
                }
                if (rim_valid) {
                    const ImVec4& c = cfg::esp::hat_col;
                    const int alpha = esp_box_geometry::scaled_alpha(
                        int(255.f * std::clamp(c.w,0.f,1.f)), cfg::esp_style::opacity);
                    const ImU32 fill = IM_COL32(int(c.x*255),int(c.y*255),int(c.z*255),alpha/4);
                    const ImU32 outline = IM_COL32(int(c.x*255),int(c.y*255),int(c.z*255),alpha);
                    for (int i=0;i<kSides;++i) {
                        const int j=(i+1)%kSides;
                        esp_dl->AddTriangleFilled(tip,rim[i],rim[j],fill);
                        esp_dl->AddLine(rim[i],rim[j],outline,1.3f);
                    }
                    for (int i=0;i<kSides;i+=3)
                        esp_dl->AddLine(tip,rim[i],outline,1.f);
                }
            }
        }

        // Rig/offscreen-only layouts do not need the two box projections,
        // distance text sizing, or 2D bounding-box work every display frame.
        if (!draw_2d) continue;

        Vector3 HeadPosition(PlayerPosition.x, PlayerPosition.y + 1.67f, PlayerPosition.z);

        ImVec2 ScreenHead, ScreenFoot;
        ++geometry_candidates;
        bool HeadVisible = world_to_screen(HeadPosition, ViewMatrix, ProjectionMatrix, ScreenHead);
        bool FootVisible = world_to_screen(PlayerPosition, ViewMatrix, ProjectionMatrix, ScreenFoot);
        if (!HeadVisible || !FootVisible) {
            ++projection_rejected;
            continue;
        }
        if (!std::isfinite(ScreenHead.x) || !std::isfinite(ScreenHead.y) ||
            !std::isfinite(ScreenFoot.x) || !std::isfinite(ScreenFoot.y)) {
            ++nonfinite_projection;
            continue;
        }
        if (ScreenHead.x < 0.f || ScreenHead.x > g_sw ||
            ScreenHead.y < 0.f || ScreenHead.y > g_sh ||
            ScreenFoot.x < 0.f || ScreenFoot.x > g_sw ||
            ScreenFoot.y < 0.f || ScreenFoot.y > g_sh) ++outside_viewport;

        // Match the reference's pixel-snapped geometry for stable sharp edges.
        // The head and foot use the same camera, with no temporal filter.
        float x1 = roundf(ScreenHead.x);
        float y1 = roundf(fminf(ScreenHead.y, ScreenFoot.y));
        float x2 = roundf(ScreenFoot.x);
        float y2 = roundf(fmaxf(ScreenHead.y, ScreenFoot.y));

        float bh = fabsf(y2 - y1);
        float bw = roundf(bh * 0.21f);
        float cx = roundf((x1 + x2) * 0.5f);

        esp_box_geometry::Box bounds{};
        if (!esp_box_geometry::make(cx, y1, y2, bw, bounds)) {
            ++invalid_2d_box;
            continue;
        }
        ImVec2 BoxMin(bounds.left, bounds.top);
        ImVec2 BoxMax(bounds.right, bounds.bottom);
        ++projected;


        float inv_dist = 1.f / (Distance + 0.1f);
        float font_sz = std::clamp(320.f * inv_dist, 8.f, 13.f);

        // ── Gradient / distance color resolve ────────────────────────────
        // Keep the selected box hue authoritative across distance and highlight states.
        const auto tint=esp_box_tint::resolve(
            {box_base.x,box_base.y,box_base.z,box_base.w},Distance,max_esp_dist,
            cfg::esp_extra::gradient);
        const ImU32 grad_col=IM_COL32(int(tint.r*255),int(tint.g*255),
                                      int(tint.b*255),int(tint.a*255));

        // ── Box Glow (soft outer halo) ───────────────────────────────────
        if (cfg::esp::box && cfg::esp_extra::glow && !low_detail) {
            const ImVec2 box_delta=esp_offset(cfg::esp_style::box_pos,bw,bh);
            ImDrawList* gdl = esp_dl;
            float gs   = cfg::esp_extra::glow_size;
            float ga   = cfg::esp_extra::glow_alpha * cfg::esp_style::opacity;
            ImVec4 gc  = ImGui::ColorConvertU32ToFloat4(grad_col);
            const int gsteps = 6;
            for (int gi = gsteps; gi >= 1; gi--) {
                float t2   = (float)gi / (float)gsteps;
                float exp2 = gs * t2;
                int   aa   = (int)(ga * (1.f - t2) * 255.f);
                if (aa < 2) continue;
                ImU32 gc2  = IM_COL32((int)(gc.x*255),(int)(gc.y*255),(int)(gc.z*255), aa);
                gdl->AddRect(
                    ImVec2(BoxMin.x+box_delta.x-exp2,BoxMin.y+box_delta.y-exp2),
                    ImVec2(BoxMax.x+box_delta.x+exp2,BoxMax.y+box_delta.y+exp2),
                    gc2, 2.f + exp2 * 0.3f, 0, 1.f);
            }
        }

        // ── Target line ──────────────────────────────────────────────────
        if (cfg::esp::target_line && line_radius > 0.f) {
            const float lx = ScreenHead.x - crosshair.x;
            const float ly = ScreenHead.y - crosshair.y;
            const float delta = std::hypot(lx, ly);
            if (std::isfinite(delta) && delta <= line_radius && delta < best_line_dist) {
                best_line_dist = delta;
                best_line_end = ScreenHead;
                best_line_offset = esp_offset(cfg::esp_style::target_line_pos,bw,bh);
                have_line_target = true;
            }
        }

        if (cfg::esp::box) {
            const ImVec2 d=esp_offset(cfg::esp_style::box_pos,bw,bh);
            dbox(esp_plus(BoxMin,d), esp_plus(BoxMax,d), cfg::esp_style::opacity,grad_col);
            // Highlight remains a separate small marker, not a box-color override.
            if(cfg::esp::target_highlight && highlighted_player == Player)
                esp_dl->AddCircleFilled(ImVec2(BoxMin.x+d.x,BoxMin.y+d.y),
                    3.2f,IM_COL32(255,78,90,int(255*cfg::esp_style::opacity)),12);
        } else if (cfg::esp::target_highlight && highlighted_player == Player) {
            const ImVec2 d = esp_offset(cfg::esp_style::box_pos, bw, bh);
            dbox(esp_plus(BoxMin,d), esp_plus(BoxMax,d), cfg::esp_style::opacity,
                 IM_COL32(255,78,90,int(255 * cfg::esp_style::opacity)));
        }

        if (cfg::esp::health) {
            const ImVec2 d=esp_offset(cfg::esp_style::health_pos,bw,bh);
            dhp(Health, esp_plus(BoxMin,d), esp_plus(BoxMax,d), bh, cfg::esp_style::opacity);
            if (cfg::esp_style::health_loss_trail) {
                const float trailing = s_health_trail.sample(Player, Enemy.net_id,
                    memv2::engine().epoch(), s_round_generation, Health, now);
                if (trailing > float(Health) + .5f) {
                    const float top = BoxMin.y+d.y, bottom = BoxMax.y+d.y;
                    const float upper = bottom - (trailing / 100.f) * (bottom-top);
                    const float lower = bottom - (float(Health) / 100.f) * (bottom-top);
                    const float x = roundf(BoxMin.x + d.x - cfg::esp_style::health_gap - cfg::esp_style::health_width);
                    esp_dl->AddRectFilled(ImVec2(x, upper),
                        ImVec2(x + cfg::esp_style::health_width, lower),
                        IM_COL32(255, 170, 78, int(170 * cfg::esp_style::opacity)));
                }
            }
        }

        if (cfg::esp::weapon) {
            const auto wfound = s_weapon_cache.find(Player);
            if (wfound != s_weapon_cache.end() &&
                wfound->second.net_id == Enemy.net_id &&
                wfound->second.read_at > 0 &&
                (wfound->second.weapon_name || wfound->second.weapon_id >= 0)) {
                // An identified weapon should use its atlas icon, not its
                // debug-friendly text label.  The v1.0.73 branch was reversed:
                // it printed every known weapon name and only attempted an
                // icon when the name was nullptr (which cannot resolve UVs).
                ImDrawList* dl = esp_dl;
                const ImVec4& c = cfg::esp::weapon_col;
                const ImU32 color = IM_COL32(int(c.x*255), int(c.y*255),
                                             int(c.z*255), int(c.w*255 * cfg::esp_style::opacity));
                const float icon_height = std::clamp(font_sz * 1.6f, 18.f, 24.f) * cfg::esp_style::icon_scale;
                const ImVec2 d=esp_offset(cfg::esp_style::weapon_pos,bw,bh);
                if (!weapon_icon_draw::draw(dl, wfound->second.weapon_name, cx+d.x,
                                            BoxMax.y + 3.f+d.y, 62.f * cfg::esp_style::icon_scale, icon_height, color)) {
                    // No asset or unknown ID: show a neutral pictogram, never
                    // the weapon's name or a potentially incorrect weapon.
                    weapon_icon_draw::unknown(dl, cx+d.x, BoxMax.y + 3.f+d.y,
                                              icon_height * .8f, color);
                }
            }
        }

        if (cfg::esp::distance) {
            const ImVec2 d=esp_offset(cfg::esp_style::distance_pos,bw,bh);
            ddist(Distance, BoxMax.x+d.x, BoxMin.y+d.y,
                  font_sz * cfg::esp_style::distance_scale, cfg::esp_style::opacity);
        }

        ImDrawList* edl = esp_dl;

        // ── Snapline ─────────────────────────────────────────────────────
        if (cfg::esp::snapline) {
            const ImVec4& snap = cfg::esp_style::snapline_col;
            const ImU32 snap_ink = IM_COL32(int(snap.x*255),int(snap.y*255),
                                              int(snap.z*255),int(snap.w*255*cfg::esp_style::opacity));
            const ImVec2 d=esp_offset(cfg::esp_style::snapline_pos,bw,bh);
            const auto segment = esp_line_geometry::anchors(
                float(g_sw), float(g_sh), x1, y1, x2, y2, cfg::esp::line_origin);
            edl->AddLine(ImVec2(segment.start.x,segment.start.y),
                         ImVec2(segment.end.x+d.x,segment.end.y+d.y),
                         snap_ink, cfg::esp_style::snapline_thickness);
        }

        // ── Head Dot ─────────────────────────────────────────────────────
        if (cfg::esp::headdot) {
            float r = std::clamp(bw * 0.22f, 2.f, 8.f) * cfg::esp_style::head_dot_scale;
            const ImVec2 d=esp_offset(cfg::esp_style::head_dot_pos,bw,bh);
            ImVec2 hc((x1 + x2) * 0.5f+d.x, y1 + r * 0.6f+d.y);
            const ImVec4& dot = cfg::esp_style::head_dot_col;
            ImU32 dot_ink = IM_COL32(int(dot.x*255),int(dot.y*255),int(dot.z*255),int(dot.w*255*cfg::esp_style::opacity));
            edl->AddCircleFilled(hc, r + 1.5f, IM_COL32(0,0,0,esp_box_geometry::scaled_alpha(120, cfg::esp_style::opacity)), 16);
            edl->AddCircleFilled(hc, r, dot_ink, 16);
            edl->AddCircleFilled(hc, r * 0.45f, IM_COL32(255,255,255,esp_box_geometry::scaled_alpha(220, cfg::esp_style::opacity)), 12);
        }


    }

    if(cfg::esp::box_3d || cfg::esp::offscreen || cfg::esp::skeleton) {
        static long long last_reference_log=0;
        if(diag::every(last_reference_log,5000))
            diag::log("ESPREF","arrows=%d boxes3d=%d segments=%d joints=%d rigs=%zu camera_age_ms=%lld",
                      reference_arrows,reference_boxes3d,reference_segments,reference_joints,
                      s_rigs.size(),now-s_camera_fresh_ms);
    }

    // ── Bomber ESP ───────────────────────────────────────────────────────
    if (cfg::esp::bomber) {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        for (const auto& player : s_bomb_candidates) {
            if (player.health <= 0 || !esp_live_policy::fresh(
                    player.sampled_at_ms, now, esp_live_policy::kSnapshotMaxAgeMs)) continue;
            const auto inventory = s_bomb_cache.find(player.object);
            const bool inventory_present = inventory != s_bomb_cache.end() &&
                inventory->second.net_id == player.net_id &&
                inventory->second.status == bomb_inventory::State::Present;
            const auto equipped = s_weapon_cache.find(player.object);
            const bool equipped_bomb = equipped != s_weapon_cache.end() &&
                equipped->second.net_id == player.net_id &&
                equipped->second.weapon_name &&
                std::strcmp(equipped->second.weapon_name, "Bomb") == 0;
            // The collection may omit the Bomb when it is being held;
            // a positively identified equipped Bomb ALWAYS wins over Absent.
            if (!inventory_present && !equipped_bomb) continue;
            ImVec2 head{};
            const Vector3 above(player.position.x, player.position.y + 1.67f, player.position.z);
            if (!world_to_screen(above, ViewMatrix, ProjectionMatrix, head)) continue;
            if (!std::isfinite(head.x) || !std::isfinite(head.y) ||
                head.x < 0 || head.x > g_sw || head.y < 0 || head.y > g_sh) continue;
            ImVec2 foot{};
            const bool has_foot=world_to_screen(player.position,ViewMatrix,ProjectionMatrix,foot);
            const float player_h=has_foot && std::isfinite(foot.y)
                ? std::clamp(std::fabs(foot.y-head.y),20.f,800.f) : 110.f;
            const ImVec2 d=esp_offset(cfg::esp_style::bomber_pos,player_h*.42f,player_h);
            (void)weapon_icon_draw::draw(dl, "Bomb", head.x + 22.f+d.x,
                                         head.y - 16.f+d.y, 22.f, 24.f,
                                         IM_COL32(255,214,110,255));
        }
    }

    // ── Target line ──────────────────────────────────────────────────────
    if (cfg::esp::target_line && have_line_target) {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        const ImVec4& c = cfg::esp::target_line_col;
        const ImU32 ink = IM_COL32(int(c.x*255), int(c.y*255),
                                   int(c.z*255), int(c.w*255 * cfg::esp_style::opacity));
        dl->AddLine(esp_plus(crosshair,best_line_offset), esp_plus(best_line_end,best_line_offset), IM_COL32(0,0,0,int(140*c.w*cfg::esp_style::opacity)), cfg::esp_style::target_line_thickness + 1.5f);
        dl->AddLine(esp_plus(crosshair,best_line_offset), esp_plus(best_line_end,best_line_offset), ink, cfg::esp_style::target_line_thickness);
    }

    static long long frame_log = 0;
    if (diag::every(frame_log, 5000)) {
        diag::log((projected || !draw_2d) ? "INFO" : "WARN",
                  "ESP frame players=%zu local=0x%llx team=%d pos=(%.2f %.2f %.2f) enemies=%d positioned=%d alive=%d projected=%d camera=0x%llx projection_candidates=%d reject_clip=%d reject_nonfinite=%d reject_box=%d off_viewport=%d",
                  s_enemies.size() + 1, (unsigned long long)s_local_player, s_local_team,
                  s_local_pos.x, s_local_pos.y, s_local_pos.z,
                  s_enemies_count, s_positioned_count, s_alive_count,
                  projected, (unsigned long long)g_camera, geometry_candidates,
                  projection_rejected, nonfinite_projection, invalid_2d_box,
                  outside_viewport);
    }
}

// ===== Drawing helpers (ported from Wolsaw with enhanced rendering) =====

void visuals::dbox(const ImVec2& t, const ImVec2& b, float a, ImU32 override_col) {
    if (a < 0.01f) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    float x1 = t.x, y1 = t.y, x2 = b.x, y2 = b.y;
    float r = cfg::esp::box_rounding;
    const float stroke = cfg::esp_style::box_thickness;

    ImU32 col;
    if (override_col != 0) {
        ImVec4 ov = ImGui::ColorConvertU32ToFloat4(override_col);
        col = IM_COL32((int)(ov.x*255),(int)(ov.y*255),(int)(ov.z*255),(int)(ov.w*255*a));
    } else {
        col = IM_COL32(
            static_cast<int>(cfg::esp::box_col.x * 255),
            static_cast<int>(cfg::esp::box_col.y * 255),
            static_cast<int>(cfg::esp::box_col.z * 255),
            static_cast<int>(cfg::esp::box_col.w * 255 * a)
        );
    }

    if (cfg::esp::box_type == 0) {
        // ── 2D solid box ──────────────────────────────────────────────────
        if (!s_low_detail)
            dl->AddRect(ImVec2(x1, y1), ImVec2(x2, y2), IM_COL32(0, 0, 0, (int)(170 * a)), r, 0, stroke + 1.5f);
        dl->AddRect(ImVec2(x1, y1), ImVec2(x2, y2), col, r, 0, stroke);
    } else if (cfg::esp::box_type == 2) {
        // Filled rectangle, with the same translucent fill in the preview.
        ImVec4 tint = ImGui::ColorConvertU32ToFloat4(col);
        dl->AddRectFilled(ImVec2(x1,y1),ImVec2(x2,y2),
            IM_COL32(int(tint.x*255),int(tint.y*255),int(tint.z*255),
                     int(tint.w*255*.20f)),r);
        dl->AddRect(ImVec2(x1,y1),ImVec2(x2,y2),col,r,0,stroke);
    } else {
        // Under sustained GPU pressure keep the same anchored corner geometry,
        // but draw eight direct segments instead of layered arcs and shadows.
        if (s_low_detail) {
            const float size = std::min(x2 - x1, y2 - y1) * cfg::esp_style::corner_ratio;
            const auto corner = [&](float cx, float cy, float dx, float dy) {
                dl->AddLine(ImVec2(cx, cy), ImVec2(cx + dx * size, cy), col, stroke);
                dl->AddLine(ImVec2(cx, cy), ImVec2(cx, cy + dy * size), col, stroke);
            };
            corner(x1, y1, 1.f, 1.f);
            corner(x2, y1, -1.f, 1.f);
            corner(x1, y2, 1.f, -1.f);
            corner(x2, y2, -1.f, -1.f);
            return;
        }
        // ── Corner box ──────────────────────────────────────────────────
        float w = x2 - x1, h = y2 - y1;
        float sz = std::min(w, h) * cfg::esp_style::corner_ratio;
        float cr = std::min(r, sz * 0.5f);

        ImU32 s1 = IM_COL32(0, 0, 0, (int)(90 * a));
        ImU32 s2 = IM_COL32(0, 0, 0, (int)(170 * a));

        auto corner = [&](float cx, float cy, float dx, float dy) {
            if (cr > 0.5f) {
                float arc_cx = cx + dx * cr;
                float arc_cy = cy + dy * cr;

                float angle_start, angle_end;
                if (dx > 0 && dy > 0) { angle_start = 3.14159265f; angle_end = 4.71238898f; }
                else if (dx < 0 && dy > 0) { angle_start = 4.71238898f; angle_end = 6.28318530f; }
                else if (dx > 0 && dy < 0) { angle_start = 1.57079632f; angle_end = 3.14159265f; }
                else { angle_start = 0.f; angle_end = 1.57079632f; }

                dl->PathArcTo(ImVec2(arc_cx + 2.f * (dx > 0 ? 1 : -1), arc_cy + 2.f * (dy > 0 ? 1 : -1)), cr, angle_start, angle_end, 8);
                dl->PathStroke(s1, 0, 2.f);
                dl->AddLine(ImVec2(cx + dx * cr, cy + 2.f * (dy > 0 ? 1 : -1)), ImVec2(cx + dx * sz, cy + 2.f * (dy > 0 ? 1 : -1)), s1, stroke + 1.0f);
                dl->AddLine(ImVec2(cx + 2.f * (dx > 0 ? 1 : -1), cy + dy * cr), ImVec2(cx + 2.f * (dx > 0 ? 1 : -1), cy + dy * sz), s1, stroke + 1.0f);

                dl->PathArcTo(ImVec2(arc_cx, arc_cy), cr, angle_start, angle_end, 8);
                dl->PathStroke(s2, 0, 1.f);
                dl->AddLine(ImVec2(cx + dx * cr, cy), ImVec2(cx + dx * sz, cy), s2, stroke);
                dl->AddLine(ImVec2(cx, cy + dy * cr), ImVec2(cx, cy + dy * sz), s2, stroke);

                dl->PathArcTo(ImVec2(arc_cx, arc_cy), cr, angle_start, angle_end, 8);
                dl->PathStroke(col, 0, 1.f);
                dl->AddLine(ImVec2(cx + dx * cr, cy), ImVec2(cx + dx * sz, cy), col, stroke);
                dl->AddLine(ImVec2(cx, cy + dy * cr), ImVec2(cx, cy + dy * sz), col, stroke);
            } else {
                dl->AddLine(ImVec2(cx + 2.f * (dx > 0 ? 1 : -1), cy + 2.f * (dy > 0 ? 1 : -1)), ImVec2(cx + dx * sz + 2.f * (dx > 0 ? 1 : -1), cy + 2.f * (dy > 0 ? 1 : -1)), s1, stroke + 1.0f);
                dl->AddLine(ImVec2(cx + 2.f * (dx > 0 ? 1 : -1), cy + 2.f * (dy > 0 ? 1 : -1)), ImVec2(cx + 2.f * (dx > 0 ? 1 : -1), cy + dy * sz + 2.f * (dy > 0 ? 1 : -1)), s1, stroke + 1.0f);

                dl->AddLine(ImVec2(cx, cy), ImVec2(cx + dx * sz, cy), s2, stroke);
                dl->AddLine(ImVec2(cx, cy), ImVec2(cx, cy + dy * sz), s2, stroke);

                dl->AddLine(ImVec2(cx, cy), ImVec2(cx + dx * sz, cy), col, stroke);
                dl->AddLine(ImVec2(cx, cy), ImVec2(cx, cy + dy * sz), col, stroke);
            }
        };

        corner(x1, y1, 1, 1);
        corner(x2, y1, -1, 1);
        corner(x1, y2, 1, -1);
        corner(x2, y2, -1, -1);
    }
}

void visuals::dhp(int hp, const ImVec2& t, const ImVec2& b, float box_h, float a) {
    if (a < 0.01f) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    hp = std::clamp(hp, 0, 100);
    float pct = hp / 100.f;

    float bw = cfg::esp_style::health_width;
    float bx = roundf(t.x - cfg::esp_style::health_gap - bw);
    float bh = b.y - t.y;
    float top_y = t.y;
    float bot_y = b.y;
    float fill_top = esp_box_geometry::fill_top(top_y, bot_y, pct);
    float fh = bot_y - fill_top;

    // Background track
    dl->AddRectFilled(ImVec2(bx - 2.f, top_y - 2.f), ImVec2(bx + bw + 2.f, bot_y + 2.f),
                      IM_COL32(0, 0, 0, (int)(130 * a)), 2.f);
    dl->AddRectFilled(ImVec2(bx, top_y), ImVec2(bx + bw, bot_y),
                      IM_COL32(20, 20, 20, (int)(180 * a)), 1.f);

    if (fh > 0.f) {
        // Dynamic green->yellow->red gradient based on HP % (from Wolsaw)
        int rT, gT, bT, rB, gB, bB;
        if (pct >= 0.5f) {
            float t2 = (pct - 0.5f) * 2.f;
            rT = (int)(0x1E + (0xFF - 0x1E) * (1.f - t2));
            gT = (int)(0xFF - (0xFF - 0xD7) * (1.f - t2));
            bT = (int)(0x6E * t2);
        } else {
            float t2 = pct * 2.f;
            rT = (int)(0xFF);
            gT = (int)(0xD7 * t2);
            bT = 0;
        }
        rB = (int)(rT * 0.7f); gB = (int)(gT * 0.7f); bB = (int)(bT * 0.7f);
        if (!cfg::esp_style::health_gradient) {
            const ImVec4& hc = cfg::esp::health_col;
            rT = rB = int(hc.x * 255.f);
            gT = gB = int(hc.y * 255.f);
            bT = bB = int(hc.z * 255.f);
        }
        const float ha = cfg::esp_style::health_gradient ? 1.f : cfg::esp::health_col.w;
        ImU32 col_top2 = IM_COL32(rT, gT, bT, (int)(255 * a * ha));
        ImU32 col_bot2 = IM_COL32(rB, gB, bB, (int)(255 * a * ha));
        dl->AddRectFilledMultiColor(
            ImVec2(bx, fill_top), ImVec2(bx + bw, bot_y),
            col_top2, col_top2, col_bot2, col_bot2);
        // Subtle shine line on left edge
        dl->AddLine(ImVec2(bx, fill_top), ImVec2(bx, bot_y),
                    IM_COL32(255,255,255,(int)(30*a)), 1.f);
    }

    if (hp < 100 && espFont && bh > 20.f) {
        char txt[8];
        snprintf(txt, sizeof(txt), "%d", hp);
        float fs = 8.f;
        ImVec2 ts = espFont->CalcTextSizeA(fs, FLT_MAX, 0.f, txt);
        float tx = roundf(bx + (bw - ts.x) * 0.5f);
        float ty = roundf(fill_top - ts.y * 0.5f);
        if (ty < top_y) ty = top_y;
        if (ty + ts.y > bot_y) ty = bot_y - ts.y;
        draw_text_outlined(dl, espFont, fs, ImVec2(tx, ty), IM_COL32(255, 255, 255, (int)(255 * a)), txt);
    }
}

void visuals::dweapon(const char* weapon, float cx, float y, float sz, float a) {
    if (!espFont || a < 0.01f || !weapon || !weapon[0]) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    ImVec2 ts = espFont->CalcTextSizeA(sz, FLT_MAX, 0.f, weapon);
    ImVec2 tp(roundf(cx - ts.x * 0.5f), roundf(y));

    ImU32 col = IM_COL32(
        static_cast<int>(cfg::esp::weapon_col.x * 255),
        static_cast<int>(cfg::esp::weapon_col.y * 255),
        static_cast<int>(cfg::esp::weapon_col.z * 255),
        static_cast<int>(cfg::esp::weapon_col.w * 255 * a)
    );
    draw_text_outlined(dl, espFont, sz, tp, col, weapon);
}

void visuals::dwicon(char icon, float cx, float y, float sz, float a) {
    if (!wiconFont || a < 0.01f || !icon) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    char txt[2] = { icon, 0 };
    ImVec2 ts = wiconFont->CalcTextSizeA(sz, FLT_MAX, 0.f, txt);
    ImVec2 tp(roundf(cx - ts.x * 0.5f), roundf(y));

    ImU32 col = IM_COL32(
        static_cast<int>(cfg::esp::weapon_col.x * 255),
        static_cast<int>(cfg::esp::weapon_col.y * 255),
        static_cast<int>(cfg::esp::weapon_col.z * 255),
        static_cast<int>(cfg::esp::weapon_col.w * 255 * a)
    );
    draw_text_outlined(dl, wiconFont, sz, tp, col, txt);
}

void visuals::ddist(float dist, float x, float y, float sz, float a) {
    if (!espFont || a < 0.01f || !std::isfinite(dist) || dist < 0.f ||
        static_cast<double>(dist) > std::numeric_limits<int>::max()) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    char txt[16];
    snprintf(txt, sizeof(txt), "%dm", static_cast<int>(dist));

    ImVec2 tp(roundf(x + 5.f), roundf(y));

    ImU32 col = IM_COL32(
        static_cast<int>(cfg::esp::distance_col.x * 255),
        static_cast<int>(cfg::esp::distance_col.y * 255),
        static_cast<int>(cfg::esp::distance_col.z * 255),
        static_cast<int>(cfg::esp::distance_col.w * 255 * a)
    );
    draw_text_outlined(dl, espFont, sz, tp, col, txt);
}

// ---- Shared accessors for aimbot (combat.cpp) ----
const std::vector<visuals::EnemyData>& visuals::enemies() {
    return s_enemies;
}
const std::vector<visuals::EnemyData>& visuals::aim_candidates() {
    return s_aim_candidates;
}
bool visuals::native_transform_layout(uint64_t object,uint32_t id,TransformLayoutInfo& out) {
    out={};
    const auto it=s_rigs.find(object);
    if(it==s_rigs.end())return false;
    const auto& r=it->second;
    const long long now=diag::now_ms();
    const auto& l=r.chosen;
    if(!r.valid||r.req.pid!=proc::pid||r.req.base!=proc::lib||
       r.req.epoch!=memv2::engine().epoch()||r.req.id!=id||
       now<r.pose.sampled_ms||now-r.pose.sampled_ms>350||
       l.pid!=proc::pid||l.data_offset<0||l.index_offset<0||
       l.entries_offset<0||l.parents_offset<0) return false;
    out={unsigned(l.data_offset),unsigned(l.index_offset),
         unsigned(l.entries_offset),unsigned(l.parents_offset),true};
    return true;
}
bool visuals::rig_bone(const EnemyData& actor,int bone_id,Vector3& out,
                       long long* pose_sample_ms) {
    const auto now=diag::now_ms();
    if((!cfg::aim::enabled && !cfg::silent::enabled && !cfg::trigger::enabled && !cfg::chams::enabled) || gameplay_paused() || actor.health<=0 || !actor.net_id ||
       !esp_live_policy::fresh(actor.sampled_at_ms,now,esp_live_policy::kSnapshotMaxAgeMs)) return false;
    const auto it=s_rigs.find(actor.object);
    if(it==s_rigs.end()) return false;
    const auto& r=it->second;
    if(!r.valid || r.req.id!=actor.net_id || r.req.pid!=proc::pid || r.req.base!=proc::lib ||
       r.req.epoch!=memv2::engine().epoch() || r.req.generation!=s_rig_generation ||
       r.req.round!=s_round_generation ||
       !rig_render_policy::fresh(r.pose.sampled_ms,now,s_rig_actor_count,s_rig_interval,
                                             s_rig_throughput.actors_per_batch)) return false;
    if (!rig_snapshot::point(r.pose,bone_id,out)) return false;
    if (pose_sample_ms) *pose_sample_ms = r.pose.sampled_ms;
    return true;
}
bool  visuals::camera_valid()    {
    return s_selected_camera != 0 && esp_live_policy::fresh(
        s_camera_fresh_ms, diag::now_ms(), esp_live_policy::kCameraMaxAgeMs);
}
visuals::CameraTelemetry visuals::camera_telemetry() {
    CameraTelemetry t{};
    if (!s_selected_camera) return t;
    t.address = s_selected_camera;
    t.sample_id = s_camera_sample_id;
    t.age_ms = s_camera_fresh_ms ? std::max(0LL, diag::now_ms() - s_camera_fresh_ms) : -1;
    t.source = t.age_ms < 0 || t.age_ms > 250 ? 3 : s_camera_source;
    return t;
}
bool visuals::camera_matrices_direct() {
    return camera_telemetry().source == 1;
}
const matrix& visuals::view_matrix()  { return s_view; }
const matrix& visuals::proj_matrix()  { return s_proj; }
Vector3 visuals::local_position()     { return s_local_pos; }
uint64_t visuals::camera_address()    { return s_selected_camera; }
uint64_t visuals::local_player_address() { return s_local_player; }
uint32_t visuals::local_network_id() { return s_previous_local_id; }

void visuals::draw_text_outlined(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text) {
    if (!font || !dl || !text || !*text || !std::isfinite(size) || size <= 0.f ||
        !std::isfinite(pos.x) || !std::isfinite(pos.y)) return;

    int a = (color >> IM_COL32_A_SHIFT) & 0xFF;
    int s1 = static_cast<int>(a * 0.4f);
    int s2 = static_cast<int>(a * 0.7f);

    if (!s_low_detail)
        dl->AddText(font, size, ImVec2(pos.x + 2.f, pos.y + 2.f), IM_COL32(0, 0, 0, s1), text);
    dl->AddText(font, size, ImVec2(pos.x + 1.f, pos.y + 1.f), IM_COL32(0, 0, 0, s2), text);
    dl->AddText(font, size, pos, color, text);
}
