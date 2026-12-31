#include "native_movement.hpp"
#include "movement_math.hpp"
#include "movement_cache_contract.hpp"
#include "hook_generation.hpp"
#include "movement_payload_offset.hpp"
#include "../game/game.hpp"
#include "../game/component_array_lookup.hpp"
#include "../game/local_command_snapshot.hpp"
#include "../other/elf_build_id_probe.hpp"
#include "../other/diag.hpp"
#include "../other/memory.hpp"
#include "../ui/cfg.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <mutex>
#include <initializer_list>
#include <dirent.h>
#include <dlfcn.h>
#include <csignal>
#include <sys/mman.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__aarch64__)
#include "native_engine_call.hpp"
#endif

namespace native_movement {
namespace {
constexpr uint64_t kPhysicsRva = 0xA7C4094;
constexpr uint64_t kPayloadSize = 0x8000;
constexpr uint32_t kSettingsOffset = 0x4000;
constexpr uint32_t kTelemetryOffset = 0x4040;
constexpr uint32_t kOriginalOffset = 0x3000;
constexpr uint32_t kRetryMilliseconds = 3000;
constexpr uint32_t kMaximumComponentObjects = 256;
constexpr std::array<uint32_t,4> kExpected{{0xD10103FF,0x6D0123E9,0xF90013FE,0xA9034FF4}};
struct Settings {
    uint32_t sequence{}, enabled{}, epoch{}, deadline{};
    uint64_t physics{}, original{};
    uint32_t bhop{}, strafe{}, activation{}, mode{};
    float minimum_speed{4.f}, strength{100.f}, pad[2]{};
};
struct Telemetry {
    uint64_t calls{}, jumps{}, strafes{};
    uint32_t token{}, ground{};
    float speed{}, peak{}, raw_x{}, raw_y{}, out_x{}, out_y{}, yaw{}, dt{};
};
static_assert(sizeof(Settings) == 64);
static_assert(sizeof(Telemetry) == 64);
static constexpr unsigned char kPayload[] = {
#include "movement_payload.inc"
};
struct State {
    int pid{-1};
    uint64_t base{}, memory{}, physics{}, owner{}, local{};
    uint32_t epoch{}, sequence{}, last_token{}, generation{1};
    uint32_t published_token{};
    bool has_published_token{};
    bool installed{}, prepared{}, build_checked{}, build_ok{};
    long long retry_after{}, discover_after{}, diagnostics_after{};
    std::array<uint32_t,4> patch{};
};
State state;
PeekCommand peeker{};
const char* message = "Desativado";
void publish(const char* value) noexcept {
    if (std::strcmp(message,value) == 0) return;
    message=value;
    diag::log("MOVEMENT", "status=%s installed=%d pid=%d", message, int(state.installed), state.pid);
}
bool context() noexcept {
    return state.pid > 0 && state.pid == proc::pid &&
           state.base != 0 && state.base == proc::lib;
}
bool named(uint64_t object, const char* expected) {
    if (!plausible(object) || (object & 7)) return false;
    const uint64_t klass=rpm<uint64_t>(object);
    if (!plausible(klass) || (klass & 7)) return false;
    std::string name, ns;
    return il2cpp::klass_identity(klass,name,ns) && name==expected;
}
uint64_t component(uint64_t local, const char* expected) {
    const uint64_t container = rpm<uint64_t>(local + 0x20);
    return component_array_lookup::find(
        container, {0x10, 0x38, v100::array_length, v100::array_data},
        [](uint64_t at, void* out, std::size_t size) { return mem_read(at, out, size); },
        [](uint64_t pointer) { return plausible(pointer) && (pointer & 7U) == 0; },
        [expected](uint64_t item) { return named(item, expected); });
}
local_command_snapshot::Status read_command(uint64_t local,
                                            local_command_snapshot::Snapshot& out) {
    return local_command_snapshot::acquire_stable(
        local, v100::player_local, v100::player_world,
        [](uint64_t at, void* data, std::size_t size) { return mem_read(at, data, size); },
        [](uint64_t address) { return plausible(address) && (address & 7U) == 0; },
        [](uint64_t object, const char* type) { return named(object, type); },
        out);
}
bool snapshot(uint64_t local, uint64_t& physics, uint32_t& token,
              const char*& reason) {
    physics = 0;
    token = 0;
    local_command_snapshot::Snapshot command{};
    const auto status = read_command(local, command);
    if (status != local_command_snapshot::Status::Valid) {
        reason = local_command_snapshot::label(status);
        return false;
    }
    const uint64_t nav = component(local, "dpp");
    if (!nav) {
        reason = "Componente de movimentação dpp não encontrado";
        return false;
    }
    const uint64_t candidate = rpm<uint64_t>(nav + 0x58);
    if (!named(candidate, "rmy")) {
        reason = "Estado físico rmy indisponível";
        return false;
    }
    if (rpm<uint64_t>(nav + 0x58) != candidate) {
        reason = "Estado físico alterado durante leitura";
        return false;
    }
    physics = candidate;
    token = command.token;
    reason = local_command_snapshot::label(local_command_snapshot::Status::Valid);
    return true;
}

bool correct_build() {
    return proc::pid>0 && proc::lib && elf_build_id_probe::matches(
        proc::lib, astra::offsets::kLibUnityBuildId,
        [](uint64_t address,void* out,std::size_t size){return mem_read(address,out,size);});
}
#if defined(__aarch64__)
struct StoppedThreads {
    std::vector<int> tids;
    bool ready=true;
    explicit StoppedThreads(int main_tid) {
        char path[64];
        std::snprintf(path,sizeof(path),"/proc/%d/task",proc::pid);
        for (int pass=0;pass<3 && ready;++pass) {
            DIR* dir=opendir(path);
            if (!dir) {ready=false;break;}
            bool added=false;
            while (auto* entry=readdir(dir)) {
                char* end=nullptr;
                const long value=std::strtol(entry->d_name,&end,10);
                if (!end || *end || value<=0 || value>INT32_MAX) continue;
                const int tid=int(value);
                if (tid==main_tid || std::find(tids.begin(),tids.end(),tid)!=tids.end()) continue;
                if (ptrace(PTRACE_SEIZE,tid,nullptr,nullptr)) {
                    if (errno==ESRCH) continue;
                    ready=false;break;
                }
                tids.push_back(tid);added=true;
                if (ptrace(PTRACE_INTERRUPT,tid,nullptr,nullptr)) {ready=false;break;}
                int status=0;
                bool stopped=false;
                const long long until=diag::now_ms()+1000;
                while (diag::now_ms()<until) {
                    const auto received=waitpid(tid,&status,__WALL|WNOHANG);
                    if (received==tid) {stopped=WIFSTOPPED(status);break;}
                    if (received<0 && errno!=EINTR) break;
                    usleep(200);
                }
                if (!stopped) {ready=false;break;}
            }
            closedir(dir);
            if (!added) break;
        }
    }
    bool pcs_outside_patch_site() const {
        if (!ready) return false;
        const uint64_t start=state.base+kPhysicsRva;
        for (int tid:tids) {
            user_pt_regs regs{};
            iovec frame{&regs,sizeof(regs)};
            if (ptrace(PTRACE_GETREGSET,tid,(void*)NT_PRSTATUS,&frame)) return false;
            if (regs.pc>=start && regs.pc-start<16) return false;
        }
        return true;
    }
    ~StoppedThreads(){for(auto it=tids.rbegin();it!=tids.rend();++it)ptrace(PTRACE_DETACH,*it,nullptr,nullptr);}
};
// POKETEXT writes aligned words, keeping adjacent original instructions intact.
bool text(native_engine_call::session& call, const std::array<uint32_t,4>& words) {
    const uint64_t location=state.base+kPhysicsRva;
    const uint64_t aligned=location & ~uint64_t(7);
    std::array<uint8_t,24> before{},after{};
    if (!mem_read(aligned,before.data(),before.size())) return false;
    after=before;
    std::memcpy(after.data()+(location-aligned),words.data(),sizeof words);
    bool success=true;
    for (std::size_t i=0;i<after.size();i+=8) {
        uint64_t value{};
        std::memcpy(&value,after.data()+i,sizeof value);
        if (ptrace(PTRACE_POKETEXT,call.tid,reinterpret_cast<void*>(aligned+i),
                   reinterpret_cast<void*>(uintptr_t(value)))) {success=false;break;}
    }
    std::array<uint32_t,4> check{};
    if (success && mem_read(location,check.data(),sizeof check) && check==words) return true;
    for (std::size_t i=0;i<before.size();i+=8) {
        uint64_t value{};
        std::memcpy(&value,before.data()+i,sizeof value);
        ptrace(PTRACE_POKETEXT,call.tid,reinterpret_cast<void*>(aligned+i),
               reinterpret_cast<void*>(uintptr_t(value)));
    }
    return false;
}
#endif
bool disable_settings() {
    if (!context() || !state.prepared) return true;
    uint32_t off=0;
    return mem_write(state.memory+kSettingsOffset+4,&off,sizeof off);
}
bool restore() {
    if (state.installed && state.pid > 0 && ::kill(state.pid, 0) != 0 && errno == ESRCH) {
        state = State{};
        publish("Processo encerrado; estado do hook descartado");
        return true;
    }
    if (!state.installed) return disable_settings();
    if (!context()) return false;
    if (!disable_settings()) return false;
    std::array<uint32_t,4> current{};
    if (!mem_read(state.base+kPhysicsRva,current.data(),sizeof current)) return false;
    if (current==kExpected) {state.installed=false;return true;}
    if (current!=state.patch) {publish("Patch do movimento modificado externamente");return false;}
#if defined(__aarch64__)
    native_engine_call::session call;
    if (!call.ready) return false;
    StoppedThreads stopped(call.tid);
    if (!stopped.ready || !stopped.pcs_outside_patch_site() ||
        (call.baseline.pc>=state.base+kPhysicsRva &&
         call.baseline.pc-state.base-kPhysicsRva<16) || !text(call,kExpected)) return false;
    state.installed=false;
    publish("Desativado");
    return true;
#else
    return false;
#endif
}
bool install(uint32_t token) {
    if (state.installed) return true;
#if defined(__aarch64__)
    std::array<uint32_t,4> current{};
    if (!mem_read(state.base+kPhysicsRva,current.data(),sizeof current) || current!=kExpected) {
        publish("Assinatura do movimento não corresponde");return false;
    }
    native_engine_call::session call;
    if (!call.ready) {publish("Sem acesso ao UnityMain");return false;}
    uint64_t result=0;
    if (!state.prepared) {
        if (!state.memory) {
            if (!call.call(native_engine_call::libc_function("mmap"),
                           {0,kPayloadSize,PROT_READ|PROT_WRITE,
                            MAP_PRIVATE|MAP_ANONYMOUS,UINT64_MAX,0},result) || !plausible(result))
                return false;
            state.memory=result;
        }
        if (!mem_write(state.memory,kPayload,sizeof kPayload)) return false;
        uint8_t trampoline[32]{};
        std::memcpy(trampoline,kExpected.data(),sizeof kExpected);
        const uint32_t branch[2]={0x58000051,0xD61F0220};
        std::memcpy(trampoline+16,branch,sizeof branch);
        const uint64_t continuation=state.base+kPhysicsRva+16;
        std::memcpy(trampoline+24,&continuation,sizeof continuation);
        if (!mem_write(state.memory+kOriginalOffset,trampoline,sizeof trampoline)) return false;
        Settings initial{};
        initial.original=state.memory+kOriginalOffset;
        if (!mem_write(state.memory+kSettingsOffset,&initial,sizeof initial)) return false;
        if (!call.call(native_engine_call::libc_function("mprotect"),
                       {state.memory,0x4000,PROT_READ|PROT_EXEC},result) || result) return false;
        state.prepared=true;
    }
    state.patch[0]=0x58000051;
    state.patch[1]=0xD61F0220;
    const uint64_t entry=state.memory+movement_entry;
    std::memcpy(&state.patch[2],&entry,sizeof entry);
    StoppedThreads stopped(call.tid);
    if (!stopped.ready || !stopped.pcs_outside_patch_site() ||
        (call.baseline.pc>=state.base+kPhysicsRva &&
         call.baseline.pc-state.base-kPhysicsRva<16) || !text(call,state.patch)) {
        publish("Thread inside movement prologue; patch deferred");
        return false;
    }
    state.installed=true;
    state.epoch=token;
    publish("Hook do movimento instalado");
    return true;
#else
    (void)token;
    publish("ARM64 necessário");
    return false;
#endif
}
bool update(uint64_t physics,uint32_t token) {
    if (!state.installed || !context()) return false;
    if (state.owner!=physics ||
        (state.has_published_token &&
         hook_generation::token_restarted(state.published_token,token))) {
        if (!disable_settings()) return false;
        state.owner=physics;
        state.epoch=token;
        // A unique generation makes existing cache entries unmatchable.
        // Do not clear remote cache while a hook may still be running.
        state.generation=hook_generation::advance(state.generation);
    }
    Settings settings{};
    const uint32_t even=(state.sequence+=2);
    settings.sequence=even-1;
    settings.enabled=1;
    settings.epoch=state.epoch;
    settings.deadline=token+12;
    settings.physics=physics;
    settings.original=state.memory+kOriginalOffset;
    settings.bhop=cfg::movement::bunny_hop;
    settings.strafe=cfg::movement::auto_strafe;
    settings.activation=uint32_t(std::clamp(cfg::movement::activation,0,1));
    settings.mode=uint32_t(std::clamp(cfg::movement::strafe_mode,0,1));
    settings.minimum_speed=std::clamp(cfg::movement::minimum_speed,1.f,6.f);
    settings.strength=std::clamp(cfg::movement::strength,0.f,100.f);
    if (peeker.active) {
        settings.mode=2;settings.bhop=settings.strafe=0;
        settings.pad[0]=peeker.world_x;
        settings.pad[1]=peeker.world_z;
    }
    settings.mode = hook_generation::pack_mode(settings.mode,state.generation);
    const bool written = mem_write(state.memory+kSettingsOffset,&settings.sequence,4) &&
           mem_write(state.memory+kSettingsOffset+4,
                     reinterpret_cast<const uint8_t*>(&settings)+4,sizeof settings-4) &&
           mem_write(state.memory+kSettingsOffset,&even,4);
    if (written) {
        state.published_token=token;
        state.has_published_token=true;
    }
    return written;
}
} // namespace

void set_peek(PeekCommand input) noexcept {
    if (!std::isfinite(input.world_x) || !std::isfinite(input.world_z) ||
        std::hypot(input.world_x,input.world_z)>1.001f) input={};
    peeker=input;
}
void tick(uint64_t local) noexcept {
    if (state.installed && state.pid > 0 && ::kill(state.pid, 0) != 0 && errno == ESRCH) {
        state = State{};
        publish("Processo encerrado; estado do hook descartado");
    }
    const bool requested=cfg::movement::bunny_hop || cfg::movement::auto_strafe || peeker.active;
    if (!requested) {
        if (state.installed) restore();
        else publish("Desativado");
        return;
    }
    if (!local || proc::pid<=0 || !proc::lib) {
        if (state.installed) restore();
        if (!state.installed) publish("Aguardando jogador local");
        return;
    }
    if (state.pid!=proc::pid || state.base!=proc::lib) {
        if (state.installed && !restore()) {publish("Hook antigo não restaurado");return;}
        state=State{};
        state.pid=proc::pid;
        state.base=proc::lib;
    }
    const long long now=diag::now_ms();
    if (now<state.retry_after) return;
    if (!state.build_checked) {
        state.build_ok=correct_build();
        state.build_checked=true;
    }
    if (!state.build_ok) {
        publish("Build-id do libunity.so incompatível");
        state.retry_after=now+kRetryMilliseconds;
        return;
    }
    // Component discovery is bounded to once every 500ms instead of scanning
    // all component types on each rendering frame.
    if (state.local!=local || !state.physics || now>=state.discover_after) {
        uint64_t physics=0;
        uint32_t token=0;
        const char* reason = nullptr;
        if (!snapshot(local,physics,token,reason)) {
            disable_settings();
            publish(reason);
            state.retry_after=now+500;
            return;
        }
        state.local=local;
        state.physics=physics;
        state.last_token=token;
        state.discover_after=now+500;
    } else {
        local_command_snapshot::Snapshot command{};
        const auto status = read_command(local, command);
        if (status != local_command_snapshot::Status::Valid) {
            disable_settings();
            publish(local_command_snapshot::label(status));
            return;
        }
        state.last_token = command.token;
    }
    if (!install(state.last_token) || !update(state.physics,state.last_token)) {
        disable_settings();
        publish("Hook de movimentação indisponível");
        state.retry_after=now+kRetryMilliseconds;
        return;
    }
    if (now>=state.diagnostics_after) {
        state.diagnostics_after=now+1000;
        Telemetry t{};
        if (mem_read(state.memory+kTelemetryOffset,&t,sizeof t)) {
            diag::log("MOVEMENT","calls=%llu jumps=%llu strafes=%llu token=%u speed=%.2f ground=%u bhop=%u strafe=%u activation=%u mode=%u strength=%.0f input=(%.2f,%.2f) output=(%.2f,%.2f)",
                      (unsigned long long)t.calls,(unsigned long long)t.jumps,
                      (unsigned long long)t.strafes,t.token,t.speed,t.ground,
                      unsigned(cfg::movement::bunny_hop), unsigned(cfg::movement::auto_strafe), unsigned(std::clamp(cfg::movement::activation,0,1)),
                      unsigned(std::clamp(cfg::movement::strafe_mode,0,1)), double(std::clamp(cfg::movement::strength,0.f,100.f)),
                      t.raw_x,t.raw_y,t.out_x,t.out_y);
        }
    }
}
void pause() noexcept {peeker={};if (restore()) publish("Desativado");}
void shutdown() noexcept {pause();}
const char* status() noexcept {return message;}
} // namespace native_movement
