// Curtis shot-synchronized external adapter for the VISION 1.1.0 runtime.
// Remote state is inspected again at the exact shot boundary. A mismatch
// disables the writer; ordinary camera and input controls are not modified.
#include "curtis_silent_runtime.hpp"
#include "curtis_shot_core.hpp"
#include "../game/local_command_snapshot.hpp"
#include "../game/math.hpp"
#include "../game/player.hpp"
#include "../game/native_awall.hpp"
#include "../ui/bar.hpp"
#include "../ui/cfg.hpp"
#include "../other/diag.hpp"
#include "visuals.hpp"
#include "vibehack_aim_core.hpp"
#include "aim_multi_bone.hpp"
#include "../curtis/shot_debugger.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace {
constexpr uint64_t kGeneratorEntry = 0x9CB0A44;
constexpr uint64_t kGeneratorFinish = 0x9CB0BA4;
constexpr uint64_t kStackSize = 0x1A0;
constexpr uint64_t kPlayerTransform = 0x68;
constexpr uint64_t kCommandLook = 0x1C;
constexpr long long kFrameMaxAgeMs = 130;
constexpr int kWorkerSleepMs = 4;
constexpr uint32_t kEntryInstruction = 0xd10003ffu | (uint32_t(kStackSize) << 10);
constexpr uint32_t kFinishInstruction = 0x910003ffu | (uint32_t(kStackSize) << 10);

struct Look {
    uint8_t has{}, reserved[3]{};
    float pitch{}, yaw{};
};
static_assert(sizeof(Look) == 12);
struct RaySpan {
    uint64_t data{};
    int32_t count{};
    uint32_t padding{};
};
static_assert(sizeof(RaySpan) == 16);
struct Target {
    uint64_t object{};
    uint32_t id{};
    Vector3 position{};
    long long sampled{};
    float score{};
    bool valid{};
};
struct Frame {
    int pid{-1};
    uint64_t lib{}, epoch{}, registry{}, local{};
    uint32_t local_id{};
    long long at{};
    Target target{};
    bool active{};
};
struct Command {
    uint64_t object{}, klass{}, provider{}, world{};
    uint32_t token{};
    Look look{};
};
struct Pending {
    Frame owner{};
    Command command{};
    uint64_t span_address{}, span_data{}, context{}, source{}, weapon{}, stack{};
    Vector4 source_rotation{};
};

std::atomic<const char*> g_status{"Desativado"};
std::atomic<uint64_t> g_paired{0};
std::mutex g_mutex;
Frame g_latest{};
std::thread g_thread;
std::atomic<bool> g_stop{false};
std::atomic<bool> g_running{false};

void status(const char* value) noexcept { g_status.store(value, std::memory_order_release); }
bool same(const Command& a,const Command& b) noexcept {
    return a.object && a.object==b.object && a.klass==b.klass && a.token==b.token &&
           a.provider==b.provider && a.world==b.world;
}
bool equal(const Look& a,const Look& b) noexcept {
    return std::memcmp(&a,&b,sizeof(a))==0;
}
bool valid_look(const Look& x) noexcept {
    return x.has <= 1 && std::isfinite(x.pitch) && std::isfinite(x.yaw) &&
           std::fabs(x.pitch) <= 360.f && std::fabs(x.yaw) <= 361.f;
}
bool current_session(const Frame& f) {
    return f.active && f.pid > 0 && f.lib && f.epoch && f.local && f.local_id &&
           f.pid==proc::pid && f.lib==proc::lib && f.epoch==memv2::engine().epoch() &&
           f.registry==g_registry.load(std::memory_order_acquire) &&
           diag::now_ms() >= f.at && diag::now_ms()-f.at <= kFrameMaxAgeMs;
}
// Do not access il2cpp::g_names from the worker. The name string pointer is
// read directly with the verified ARM64 class layout for this build.
bool named(uint64_t object,const char* expected) {
    uint64_t klass=0, name=0;
    if (!obj_ptr(object) || !mem_read(object,&klass,8) || !obj_ptr(klass) ||
        !mem_read(klass+0x188,&name,8) || !obj_ptr(name)) return false;
    char bytes[32]{};
    const size_t length=std::strlen(expected);
    return length>0 && length<sizeof(bytes) &&
           mem_read(name,bytes,length+1) && std::memcmp(bytes,expected,length)==0 &&
           bytes[length]=='\0';
}
bool read_command(const Frame& f,Command& out) {
    out={};
    if (!current_session(f)) return false;
    local_command_snapshot::Snapshot snapshot{};
    const auto result=local_command_snapshot::acquire_stable(
        f.local,v100::player_local,v100::player_world,
        [](uint64_t a,void* p,size_t len){return mem_read(a,p,len);},
        [](uint64_t p){return obj_ptr(p);},
        [](uint64_t p,const char* type){return named(p,type);},snapshot);
    if (result!=local_command_snapshot::Status::Valid) return false;
    out.object=snapshot.command;
    out.provider=snapshot.store;
    out.world=snapshot.world;
    out.token=snapshot.token;
    if (!out.token || !mem_read(out.object,&out.klass,8) || !obj_ptr(out.klass) ||
        !mem_read(out.object+kCommandLook,&out.look,sizeof(out.look)) ||
        !valid_look(out.look)) return false;
    uint32_t local_id=0;
    return mem_read(f.local+v100::net_object_id,&local_id,4) && local_id==f.local_id;
}
bool native_rotation(uint64_t native,Vector4& rotation) {
    uint64_t hierarchy=0,entries=0,parents=0;
    int index=-1;
    uint32_t capacity=0;
    if (!obj_ptr(native) || !mem_read(native+0x28,&hierarchy,8) ||
        !obj_ptr(hierarchy) || !mem_read(native+0x30,&index,4) ||
        index<0 || index>8192 ||
        !mem_read(hierarchy+0x10,&capacity,4) || capacity==0 ||
        capacity>8192 || index>=int(capacity) ||
        !mem_read(hierarchy+0x18,&entries,8) ||
        entries!=hierarchy+0x90 ||
        !mem_read(hierarchy+0x20,&parents,8) || !obj_ptr(parents)) return false;
    player::TransformEntry current{};
    if (!mem_read(entries+uint64_t(index)*sizeof(current),&current,sizeof(current)) ||
        !player::entry_valid(current)) return false;
    rotation=current.rotation;
    if (!player::normalize_quaternion(rotation)) return false;
    int parent=-1;
    if (!mem_read(parents+uint64_t(index)*4,&parent,4)) return false;
    int visited[128]{};
    int count=0;
    while (parent>=0) {
        if (parent>=int(capacity) || count>=128 || parent==index ||
            std::find(visited,visited+count,parent)!=visited+count) return false;
        visited[count++]=parent;
        player::TransformEntry ancestor{};
        if (!mem_read(entries+uint64_t(parent)*sizeof(ancestor),&ancestor,sizeof(ancestor)) ||
            !player::entry_valid(ancestor)) return false;
        Vector4 q=ancestor.rotation;
        if (!player::normalize_quaternion(q)) return false;
        rotation=player::quaternion_multiply(q,rotation);
        if (!mem_read(parents+uint64_t(parent)*4,&parent,4)) return false;
    }
    return parent==-1 && player::normalize_quaternion(rotation);
}
bool read_source(const Frame& f,uint64_t source,Vector4& rotation) {
    uint64_t component=0,canonical=0,native=0;
    return current_session(f) && obj_ptr(source) && named(source,"Transform") &&
           mem_read(f.local+kPlayerTransform,&component,8) && obj_ptr(component) &&
           mem_read(component+v100::transform_b,&canonical,8) && canonical==source &&
           mem_read(source+v100::unity_cached_ptr,&native,8) && obj_ptr(native) &&
           native_rotation(native,rotation);
}
bool valid_signatures(const Frame& f) {
    if (!current_session(f) ||
        f.lib+kGeneratorFinish < f.lib ||
        kGeneratorEntry<v100::text_begin || kGeneratorFinish>=v100::text_end) return false;
    // Do not accept heuristic library matches: the Curtis offsets are bound
    // to the exact Standoff 2 1.1.0 ELF build-id, not just the game version.
    if (!elf_build_id_probe::matches(f.lib,astra::offsets::kLibUnityBuildId,
            [](uint64_t address,void* result,size_t count) {
                return mem_read(address,result,count);
            })) return false;
    // Verify the generator's exact displaced instructions BEFORE ptrace.
    uint32_t entry=0,finish=0;
    return mem_read(f.lib+kGeneratorEntry,&entry,sizeof(entry)) &&
           mem_read(f.lib+kGeneratorFinish,&finish,sizeof(finish)) &&
           entry==kEntryInstruction && finish==kFinishInstruction;
}
bool owner_matches(const Frame& f,uint64_t context,uint64_t& source,uint64_t& weapon) {
    if (!current_session(f) || !obj_ptr(context)) return false;
    uint32_t owner=0;
    uint8_t context_team=0,player_team=0,local_flag=0;
    return mem_read(context,&owner,4) && owner==f.local_id &&
           mem_read(context+0x10,&context_team,1) &&
           mem_read(f.local+v100::player_team,&player_team,1) &&
           (player_team==1 || player_team==2) && context_team==player_team &&
           mem_read(f.local+v100::player_local,&local_flag,1) && local_flag==1 &&
           mem_read(context+0x18,&source,8) && obj_ptr(source) &&
           mem_read(context+0x50,&weapon,8) && obj_ptr(weapon);
}
bool target_current(const Frame& f) {
    if (!current_session(f) || !f.target.valid || !obj_ptr(f.target.object) ||
        !f.target.id || f.target.sampled<=0 || diag::now_ms()<f.target.sampled ||
        diag::now_ms()-f.target.sampled>kFrameMaxAgeMs) return false;
    uint32_t id=0;
    return mem_read(f.target.object+v100::net_object_id,&id,4) && id==f.target.id;
}

// Curtis's paired update: both the live command and the exact Ray returned by
// the paused generator must change, or both are conditionally rolled back.
bool apply_pair(const Pending& pending,const vision_shot_pair::Ray& original,
                const vision_shot_pair::Pair& pair) {
    if (!pair.valid || !target_current(pending.owner)) return false;
    Command current{};
    if (!read_command(pending.owner,current) || !same(current,pending.command) ||
        !equal(current.look,pending.command.look)) return false;
    Look desired=current.look;
    desired.has=1;
    desired.pitch=pair.look.pitch;
    desired.yaw=pair.look.yaw;
    if (!valid_look(desired)) return false;
    vision_shot_pair::Ray ray{};
    if (!mem_read(pending.span_data,&ray,sizeof(ray)) ||
        std::memcmp(&ray,&original,sizeof(ray))!=0) return false;
    bool wrote_command=false,wrote_ray=false;
    const auto rollback=[&]() {
        Command observed{};
        if (wrote_ray && mem_read(pending.span_data,&ray,sizeof(ray)) &&
            std::memcmp(&ray,&pair.ray,sizeof(ray))==0)
            mem_write(pending.span_data,&original,sizeof(original));
        if (wrote_command && read_command(pending.owner,observed) &&
            same(observed,pending.command) && equal(observed.look,desired))
            mem_write(pending.command.object+kCommandLook,&pending.command.look,sizeof(Look));
    };
    if (!mem_write(pending.command.object+kCommandLook,&desired,sizeof(desired))) return false;
    wrote_command=true;
    if (!read_command(pending.owner,current) || !same(current,pending.command) ||
        !equal(current.look,desired)) { rollback(); return false; }
    if (!mem_write(pending.span_data,&pair.ray,sizeof(pair.ray))) { rollback(); return false; }
    wrote_ray=true;
    if (!mem_read(pending.span_data,&ray,sizeof(ray)) ||
        std::memcmp(&ray,&pair.ray,sizeof(ray))!=0 ||
        !read_command(pending.owner,current) || !same(current,pending.command) ||
        !equal(current.look,desired)) { rollback(); return false; }
    return true;
}

struct Controller {
    shot_debugger::session debugger;
    std::unordered_map<int,Pending> pending;
    int pid{-1}; uint64_t lib{},epoch{},local{};
    long long last_start{};
    uint64_t skipped{},failed{};
    void stop() {
        debugger.stop(); pending.clear(); pid=-1; lib=epoch=local=0;
    }
    void enter(int tid,const shot_debugger::registers& regs,const Frame& f) {
        pending.erase(tid);
        if (!target_current(f) || !obj_ptr(regs.x[1]) || !obj_ptr(regs.x[2])) return;
        Pending p{};
        p.owner=f; p.span_address=regs.x[1]; p.context=regs.x[2]; p.stack=regs.sp;
        if (!owner_matches(f,p.context,p.source,p.weapon) ||
            !read_source(f,p.source,p.source_rotation) ||
            !read_command(f,p.command)) { ++skipped; return; }
        RaySpan span{};
        if (!mem_read(p.span_address,&span,sizeof(span)) || span.count!=1 ||
            !obj_ptr(span.data)) { ++skipped; return; }
        p.span_data=span.data;
        pending.emplace(tid,p);
    }
    void finish(int tid,const shot_debugger::registers& regs) {
        auto it=pending.find(tid);
        if (it==pending.end()) return;
        Pending p=it->second; pending.erase(it);
        uint64_t source=0,weapon=0;
        RaySpan span{};
        Command command{};
        if (regs.sp+kStackSize!=p.stack ||
            !owner_matches(p.owner,p.context,source,weapon) ||
            source!=p.source || weapon!=p.weapon ||
            !target_current(p.owner) ||
            !mem_read(p.span_address,&span,sizeof(span)) ||
            span.count!=1 || span.data!=p.span_data ||
            !read_command(p.owner,command) || !same(command,p.command) ||
            !equal(command.look,p.command.look)) { ++skipped; return; }
        vision_shot_pair::Ray ray{};
        if (!mem_read(p.span_data,&ray,sizeof(ray))) { ++failed; return; }
        vision_shot_pair::Snapshot shot{};
        shot.pid=p.owner.pid; shot.base=p.owner.lib; shot.epoch=p.owner.epoch;
        shot.command=p.command.object; shot.generator=p.owner.lib+kGeneratorEntry;
        shot.token=p.command.token; shot.sampled_ms=p.owner.at;
        shot.original=ray; shot.source_rotation=p.source_rotation;
        const auto pair=vision_shot_pair::plan(shot,p.owner.target.position);
        if (!pair.valid) { ++skipped; status("Raio do disparo rejeitado"); return; }
        if (apply_pair(p,ray,pair)) {
            g_paired.fetch_add(1,std::memory_order_relaxed);
            status("Silent Aim: disparo sincronizado");
        } else { ++failed; status("Falha na transacao do disparo"); }
    }
    void step(const Frame& f) {
        if (!current_session(f)) {
            stop(); status("Aguardando sessao valida"); return;
        }
        if (pid!=f.pid || lib!=f.lib || epoch!=f.epoch || local!=f.local) {
            stop(); pid=f.pid; lib=f.lib; epoch=f.epoch; local=f.local;
        }
        if (!debugger.running() && (!last_start || diag::now_ms()-last_start>=2000)) {
            last_start=diag::now_ms();
            if (!valid_signatures(f)) { status("Assinatura do gerador nao validada"); return; }
            Command command{};
            if (!read_command(f,command)) { status("Comando local indisponivel"); return; }
            if (!debugger.start(f.pid,f.lib+kGeneratorEntry,f.lib+kGeneratorFinish,kStackSize)) {
                status("Falha ao iniciar monitor Curtis"); return;
            }
            status("Curtis: aguardando disparo");
        }
        if (debugger.error()) {
            stop(); status("Monitor de disparo indisponivel"); return;
        }
        if (!debugger.running()) return;
        // The callback only executes while the game's owner thread is paused.
        debugger.poll([&](int event,int tid,const shot_debugger::registers& regs) {
            if (event==1) enter(tid,regs,f);
            else finish(tid,regs);
        });
        if (debugger.ready() && !f.target.valid)
            status("Curtis: aguardando alvo no FOV");
        static long long last_status_log=0;
        if (diag::every(last_status_log,2000))
            diag::log("SILENTCURTIS",
                "pid=%d ready=%d entries=%llu paired=%llu skipped=%llu failed=%llu status=%s",
                f.pid,int(debugger.ready()),
                (unsigned long long)debugger.entries(),
                (unsigned long long)g_paired.load(std::memory_order_relaxed),
                (unsigned long long)skipped,(unsigned long long)failed,
                g_status.load(std::memory_order_acquire));
    }
};

void worker_loop() {
    Controller controller;
    while (!g_stop.load(std::memory_order_acquire)) {
        Frame f{};
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            f=g_latest;
        }
        if (!f.active) {
            controller.stop(); status("Desativado ou jogo sem foco");
        } else controller.step(f);
        std::this_thread::sleep_for(std::chrono::milliseconds(kWorkerSleepMs));
    }
    controller.stop(); status("Desativado");
    g_running.store(false,std::memory_order_release);
}
} // namespace

void curtis_silent::publish(bool game_focused) {
    Frame next{};
    if (cfg::silent::enabled && game_focused && !ui::bar::g_open &&
        !visuals::gameplay_paused() && visuals::camera_valid() &&
        visuals::camera_matrices_direct() && proc::pid>0 && proc::lib) {
        next.pid=proc::pid; next.lib=proc::lib; next.epoch=memv2::engine().epoch();
        next.registry=g_registry.load(std::memory_order_acquire);
        next.local=visuals::local_player_address();
        next.local_id=visuals::local_network_id();
        next.at=diag::now_ms();
        next.active=obj_ptr(next.local) && next.local_id && next.registry;
        if (next.active) {
            const float fov=vibehack_aim::fov_radius_pixels(
                std::clamp(cfg::silent::fov,1.f,85.f),g_sh,
                std::fabs(visuals::proj_matrix().m22));
            const uint64_t world=rpm<uint64_t>(next.local+v100::player_world);
            const Vector3 eye=visuals::local_position();
            int best_index=-1;
            float best_score=1.e30f;
            for (const auto& enemy:visuals::aim_candidates()) {
                if (!obj_ptr(enemy.object) || !enemy.net_id || enemy.health<=0 ||
                    enemy.distance<0.f || enemy.distance>cfg::silent::max_dist ||
                    next.at<enemy.sampled_at_ms || next.at-enemy.sampled_at_ms>kFrameMaxAgeMs) continue;
                for (int index=0;index<aim_multi_bone::kCount;++index) {
                    if (!aim_multi_bone::selected(cfg::silent::bone_mask,index)) continue;
                    Vector3 point{};
                    const int bone=vibehack_aim::bone_id(index);
                    if (bone<0 || !visuals::rig_bone(enemy,bone,point)) continue;
                    ImVec2 screen{};
                    if (!world_to_screen(point,visuals::view_matrix(),visuals::proj_matrix(),screen)) continue;
                    const float distance=std::hypot(screen.x-g_sw*.5f,screen.y-g_sh*.5f);
                    if (!std::isfinite(distance) || distance>fov || distance>=best_score) continue;
                    if (cfg::silent::visible_check) {
                        if (!native_awall::ready(world)) continue;
                        const Vector3 delta=point-eye;
                        const float length=Vector3::Magnitude(delta);
                        if (!std::isfinite(length) || length<=.01f) continue;
                        const float hit=native_awall::closest(world,eye,delta/length,length);
                        if (!std::isfinite(hit) || hit<length-.05f) continue;
                    }
                    best_score=distance;
                    next.target={enemy.object,enemy.net_id,point,enemy.sampled_at_ms,distance,true};
                    best_index=index;
                }
            }
            (void)best_index;
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_latest=next;
    }
    if (cfg::silent::enabled && !g_running.load(std::memory_order_acquire) &&
        !g_thread.joinable()) {
        g_stop.store(false,std::memory_order_release);
        g_running.store(true,std::memory_order_release);
        g_thread=std::thread(worker_loop);
    }
}

void curtis_silent::shutdown() {
    g_stop.store(true,std::memory_order_release);
    if (g_thread.joinable()) g_thread.join();
    std::lock_guard<std::mutex> lock(g_mutex);
    g_latest={};
    g_running.store(false,std::memory_order_release);
}
const char* curtis_silent::status() noexcept { return g_status.load(std::memory_order_acquire); }
std::uint64_t curtis_silent::paired_shots() noexcept { return g_paired.load(std::memory_order_relaxed); }
