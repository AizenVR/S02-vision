// No Recoil native patch adapter. The previous implementation wrote the
// short-lived WeaponContext.RecoilMult field, which the game recalculated.
// This adapter uses the instruction sites from the supplied Nexorium build,
// validates every byte at runtime and restores on disable/session shutdown.
// A verified instruction replacement is NOT proof of a visible in-game effect.
#include "native_recoil.hpp"
#include "recoil_instruction_patch.hpp"
#include "../game/offsets_authoritative_110.hpp"
#include "../other/memory.hpp"
#include "../other/diag.hpp"
#include "../ui/cfg.hpp"
#include <cstdint>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <algorithm>
#include <vector>
#include <dirent.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <unistd.h>

namespace native_recoil {
namespace {
constexpr long long kRetryIntervalMs = 3000;
constexpr long long kIntegrityIntervalMs = 1200;
constexpr long long kThreadStopDeadlineMs = 1000;
constexpr std::size_t kMaxGameThreads = 256;
constexpr int kMaxFreezePasses = 3;
int target_pid = -1;
uint64_t target_base = 0;
long long next_attempt_ms = 0;
long long next_integrity_ms = 0;
bool last_enabled = false;
recoil_instruction_patch::Group patch{};
const char* engine_state = "Disabled";
const char* effect_state = "Disabled";

void publish(const char* engine, const char* effect) {
    if (std::strcmp(engine_state, engine) != 0 ||
        std::strcmp(effect_state, effect) != 0) {
        engine_state = engine;
        effect_state = effect;
        diag::log("RECOIL", "patch_state=%s effect=%s pid=%d", engine, effect, target_pid);
    }
}

bool target_alive(int pid) {
    if (pid <= 0) return false;
    if (::kill(pid, 0) == 0) return true;
    return errno == EPERM;
}

bool read_word(uint64_t rva, uint32_t& value) {
    value = 0;
    if (!target_base || rva > UINT64_MAX - target_base) return false;
    return mem_read(target_base + rva, &value, sizeof(value));
}

#if defined(__aarch64__)
class FrozenThreads {
    struct Thread { int tid = 0; bool stopped = false; };
    std::vector<Thread> threads_;
    int pid_ = -1;
    bool ready_ = false;

    bool contains(int tid) const {
        for (const auto& entry : threads_) if (entry.tid == tid) return true;
        return false;
    }
    bool wait_for_stop(Thread& entry, long long deadline) {
        while (diag::now_ms() < deadline) {
            int status = 0;
            const auto result = ::waitpid(entry.tid, &status, __WALL | WNOHANG);
            if (result == entry.tid) {
                if (WIFSTOPPED(status)) {
                    entry.stopped = true;
                    return true;
                }
                return false;
            }
            if (result < 0 && errno != EINTR) return false;
            ::usleep(1000);
        }
        return false;
    }
    bool collect() {
        char path[64];
        std::snprintf(path, sizeof(path), "/proc/%d/task", pid_);
        DIR* dir = ::opendir(path);
        if (!dir) return false;
        bool ok = true;
        while (dirent* entry = ::readdir(dir)) {
            char* end = nullptr;
            const long parsed = std::strtol(entry->d_name, &end, 10);
            if (!end || *end != '\0' || parsed <= 0 || parsed > INT32_MAX) continue;
            const int tid = static_cast<int>(parsed);
            if (contains(tid)) continue;
            if (threads_.size() >= kMaxGameThreads) { ok = false; break; }
            if (::ptrace(PTRACE_SEIZE, tid, nullptr, nullptr) != 0) {
                if (errno == ESRCH) continue;
                ok = false; break;
            }
            threads_.push_back({tid, false});
            if (::ptrace(PTRACE_INTERRUPT, tid, nullptr, nullptr) != 0) {
                ok = false; break;
            }
        }
        ::closedir(dir);
        if (!ok) return false;
        const auto deadline = diag::now_ms() + kThreadStopDeadlineMs;
        for (auto& entry : threads_)
            if (!entry.stopped && !wait_for_stop(entry, deadline)) return false;
        return true;
    }
public:
    explicit FrozenThreads(int pid) : pid_(pid) {
        if (pid <= 0) return;
        for (int i = 0; i < kMaxFreezePasses; ++i) {
            const auto before = threads_.size();
            if (!collect()) return;
            if (threads_.size() == before && !threads_.empty()) {
                ready_ = true;
                return;
            }
        }
        // A fourth probe catches new threads after the last freeze pass.
        const auto before = threads_.size();
        ready_ = collect() && threads_.size() == before && !threads_.empty();
    }
    FrozenThreads(const FrozenThreads&) = delete;
    FrozenThreads& operator=(const FrozenThreads&) = delete;
    ~FrozenThreads() {
        for (auto it = threads_.rbegin(); it != threads_.rend(); ++it) {
            if (!it->stopped) {
                ::ptrace(PTRACE_INTERRUPT, it->tid, nullptr, nullptr);
                (void)wait_for_stop(*it, diag::now_ms() + 100);
            }
            if (::ptrace(PTRACE_DETACH, it->tid, nullptr, nullptr) != 0 &&
                errno != ESRCH) {
                diag::log("RECOIL", "ptrace_detach_failed tid=%d errno=%d", it->tid, errno);
            }
        }
    }
    bool ready() const noexcept { return ready_; }
    int patch_thread() const noexcept { return ready_ ? threads_.front().tid : -1; }
};

bool patch_word(int tid, uint64_t rva, uint32_t replacement) {
    if (tid <= 0 || !target_base || rva > UINT64_MAX - target_base) return false;
    const uint64_t address = target_base + rva;
    // ptrace writes one aligned machine word; preserve the neighboring ARM64
    // instruction when the patch site lies in the upper half of that word.
    const uint64_t aligned = address & ~uint64_t(7);
    if (address - aligned != 0 && address - aligned != 4) return false;
    uint64_t old_word = 0;
    if (!mem_read(aligned, &old_word, sizeof(old_word))) return false;
    const unsigned shift = unsigned(address - aligned) * 8;
    const uint64_t mask = uint64_t(0xFFFFFFFF) << shift;
    const uint64_t updated = (old_word & ~mask) | (uint64_t(replacement) << shift);
    if (::ptrace(PTRACE_POKETEXT, tid,
                 reinterpret_cast<void*>(aligned),
                 reinterpret_cast<void*>(updated)) != 0) {
        diag::log("RECOIL", "ptrace_write_failed rva=0x%llx errno=%d",
                  static_cast<unsigned long long>(rva), errno);
        return false;
    }
    uint32_t actual = 0;
    return read_word(rva, actual) && actual == replacement;
}
#endif

bool verified_game_build() {
    if (proc::pid <= 0 || !proc::lib) return false;
    return elf_build_id_probe::matches(
        proc::lib, astra::offsets::kLibUnityBuildId,
        [](uint64_t address, void* out, std::size_t count) {
            return mem_read(address, out, count);
        });
}

bool change_patch(bool enable) {
#if defined(__aarch64__)
    if (target_pid <= 0 || target_pid != proc::pid ||
        target_base != proc::lib || !verified_game_build()) {
        publish("Unverified game build / process", "Inactive");
        return false;
    }
    FrozenThreads threads(target_pid);
    if (!threads.ready()) {
        publish("Cannot stop game threads", "Inactive");
        return false;
    }
    const int tid = threads.patch_thread();
    auto read = [](uint64_t rva, uint32_t& word) { return read_word(rva, word); };
    auto write = [tid](uint64_t rva, uint32_t word) {
        return patch_word(tid, rva, word);
    };
    const bool success = enable ? patch.apply(read, write) : patch.restore(read, write);
    if (success) publish(enable ? "Instruction patch applied" : "Original instructions restored",
                         enable ? "Applied; in-game effect unverified" : "Disabled");
    else publish(patch.pending() ? "Restore pending; do not reapply" :
                 "Signature mismatch or write failure", "Inactive");
    return success;
#else
    (void)enable;
    publish("Requires ARM64", "Inactive");
    return false;
#endif
}

void synchronize_session() {
    if (target_pid == proc::pid && target_base == proc::lib) return;
    if (patch.pending() && target_alive(target_pid)) {
        publish("Game PID changed; old patch restoration pending", "Inactive");
        return;
    }
    patch = {};
    target_pid = proc::pid;
    target_base = proc::lib;
    next_attempt_ms = 0;
    next_integrity_ms = 0;
}

void advance(bool enabled) {
    if (enabled != last_enabled) {
        last_enabled = enabled;
        diag::log("RECOIL", "toggle no_recoil=%d", int(enabled));
        next_attempt_ms = 0;
    }
    synchronize_session();
    if (target_pid != proc::pid || target_base != proc::lib) return;
    if (proc::pid <= 0 || !proc::lib) {
        publish(enabled ? "Waiting for game" : "Disabled", "Inactive");
        return;
    }
    const auto now = diag::now_ms();
    if (!enabled) {
        if (!patch.pending()) {
            publish("Disabled", "Disabled");
        } else if (now >= next_attempt_ms) {
            next_attempt_ms = now + kRetryIntervalMs;
            (void)change_patch(false);
        }
        return;
    }
    if (now < next_attempt_ms) return;
    if (patch.pending()) {
        if (now < next_integrity_ms) return;
        next_integrity_ms = now + kIntegrityIntervalMs;
        if (patch.installed(read_word)) {
            publish("Instruction patch present", "Applied; in-game effect unverified");
            return;
        }
        // Never install a second patch when restoration is unresolved.
        next_attempt_ms = now + kRetryIntervalMs;
        (void)change_patch(false);
        return;
    }
    next_attempt_ms = now + kRetryIntervalMs;
    if (!verified_game_build()) {
        publish("Game build identity not verified", "Inactive");
        return;
    }
    (void)change_patch(true);
    next_integrity_ms = now + kIntegrityIntervalMs;
}
} // namespace

void tick(uint64_t) noexcept { advance(cfg::recoil::no_recoil); }
void pause() noexcept { advance(false); }
const char* status() noexcept { return engine_state; }
const char* recoil_status() noexcept { return effect_state; }
} // namespace native_recoil
