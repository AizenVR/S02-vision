
// ================================================================================
// [TG] @imguisource_bot -> @ImGui_Source_FIXNEY (ImGui Source) -> @il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once

#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>
#include <sys/uio.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include "../protect/oxorany.hpp"
#include "diag.hpp"
#include "raw_syscall_status.hpp"
#include "memory_engine_v2.hpp"
#include "../game/typeinfo_guard.hpp"
#include "../game/offsets_authoritative_110.hpp"
#include "elf_build_id_probe.hpp"
#include "lib_probe_policy.hpp"

// Called from game.hpp after all game state globals are visible.
// Registered via game::register_full_reset().
namespace game_reset {
    inline void (*fn)() = nullptr;
    inline void (*pre_change)() = nullptr;
    inline void (*feature_stop)() = nullptr;
    inline void before_change() {
        if (feature_stop) feature_stop();
        if (pre_change) pre_change();
    }
    inline void full() { if (fn) fn(); }
}

namespace proc {
    inline int pid = -1;
    inline uint64_t lib = 0;
    inline int fd = -1;
    inline int pm = -1;       // read-only /proc/<pid>/mem fallback
    inline int pm_write = -1; // optional read-write handle for pwrite fallback
    // Read-only native collider reader: match target userspace pointer ranges.
#if defined(__x86_64__)
    inline constexpr uint64_t kAddressLimit = 0x0000800000000000ULL;
#else
    inline constexpr uint64_t kAddressLimit = 0x0001000000000000ULL;
#endif
}

namespace sys {
    #if defined(__aarch64__)
    static constexpr long SYS_openat = 56;
    static constexpr long SYS_close = 57;
    static constexpr long SYS_read = 63;
    static constexpr long SYS_getdents64 = 61;
    static constexpr long SYS_vm_read = 270;
    static constexpr long SYS_vm_write = 271;
    #elif defined(__x86_64__)
    static constexpr long SYS_openat = 257;
    static constexpr long SYS_close = 3;
    static constexpr long SYS_read = 0;
    static constexpr long SYS_getdents64 = 217;
    static constexpr long SYS_vm_read = 310;
    static constexpr long SYS_vm_write = 311;
    #endif

    #ifndef AT_FDCWD
    #define AT_FDCWD -100
    #endif

    static inline long sc6(long n, long a1, long a2, long a3, long a4, long a5, long a6) {
        long r;
        #if defined(__aarch64__)
        register long x8 __asm__("x8") = n;
        register long x0 __asm__("x0") = a1;
        register long x1 __asm__("x1") = a2;
        register long x2 __asm__("x2") = a3;
        register long x3 __asm__("x3") = a4;
        register long x4 __asm__("x4") = a5;
        register long x5 __asm__("x5") = a6;
        __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
        r = x0;
        #elif defined(__x86_64__)
        register long rax asm("rax") = n;
        register long rdi asm("rdi") = a1;
        register long rsi asm("rsi") = a2;
        register long rdx asm("rdx") = a3;
        register long r10 asm("r10") = a4;
        register long r8 asm("r8") = a5;
        register long r9 asm("r9") = a6;
        asm volatile("syscall" : "=a"(r) : "a"(rax), "D"(rdi), "S"(rsi), "d"(rdx), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
        #else
        r = syscall(n, a1, a2, a3, a4, a5, a6);
        #endif
        return r;
    }

    static inline int openat(int fd, const char* p, int f) {
        return static_cast<int>(sc6(SYS_openat, fd, reinterpret_cast<long>(p), f, 0, 0, 0));
    }

    static inline int close(int fd) {
        return static_cast<int>(sc6(SYS_close, fd, 0, 0, 0, 0, 0));
    }

    static inline long read(int fd, void* b, size_t c) {
        return sc6(SYS_read, fd, reinterpret_cast<long>(b), c, 0, 0, 0);
    }

    static inline long getdents64(int fd, void* d, size_t c) {
        return sc6(SYS_getdents64, fd, reinterpret_cast<long>(d), c, 0, 0, 0);
    }

    static inline long vm_read(int pid, struct iovec* l, unsigned long lc, struct iovec* r, unsigned long rc) {
        return sc6(SYS_vm_read, pid, reinterpret_cast<long>(l), lc, reinterpret_cast<long>(r), rc, 0);
    }

    static inline long vm_write(int pid, struct iovec* l, unsigned long lc, struct iovec* r, unsigned long rc) {
        return sc6(SYS_vm_write, pid, reinterpret_cast<long>(l), lc, reinterpret_cast<long>(r), rc, 0);
    }
}

struct linux_dirent64 {
    uint64_t d_ino;
    int64_t d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[];
};

inline bool addr_valid(uint64_t a) {
    return a >= 0x1000;
}

// Keep the original mem_read/mem_write ABI. V2 is opt-in for detailed reads,
// mapping, snapshots and async jobs; existing features are unaffected.
inline bool mem_read(uint64_t a, void* b, size_t l);
inline bool mem_write(uint64_t a, const void* b, size_t l);
namespace memv2 {
    inline Engine& engine() {
        static Engine instance(&::mem_read, &::mem_write);
        return instance;
    }
    template <class T> inline Result rpm_checked(uint64_t address, T& value) {
        return engine().read_value(address, value);
    }
}

inline bool mem_read(uint64_t a, void* b, size_t l) {
    auto& v2 = memv2::engine();
    v2.bind(proc::pid, proc::lib);
    struct IoScope {
        memv2::Engine& engine;
        size_t requested;
        bool success = false;
        std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
        ~IoScope() {
            const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - begin).count();
            engine.record_read(success, success ? requested : 0, uint64_t(micros));
        }
    } scope{v2, l};
    if (b == nullptr || l == 0 || l > 8 * 1024 * 1024) return false;
    if (proc::pid <= 0 || a == 0) {
        std::memset(b, 0, l);
        return false;
    }

    // In the verified arm64 game, valid addresses are above 4 GiB. Values
    // like 0xCC00000001 in the logs came from non-pointer fields. Reject
    // those before entering the kernel; never issue 2 syscalls for them.
#if defined(__aarch64__)
    if ((proc::lib && (a < 0x100000000ULL || a >= 0x0001000000000000ULL)) ||
        a < 0x1000 || l > 8 * 1024 * 1024 || a + l < a) {
#else
    if (a < 0x1000 || l > 8 * 1024 * 1024 || a + l < a) {
#endif
        std::memset(b, 0, l);
        return false;
    }

    struct iovec loc[1];
    struct iovec rem[1];

    loc[0].iov_base = b;
    loc[0].iov_len = l;
    rem[0].iov_base = reinterpret_cast<void*>(a);
    rem[0].iov_len = l;

    // Capture the raw syscall result before invoking any libc fallback.
    // Reading errno directly after sc6() is wrong on ARM64: sc6() returns
    // -errno and does not set thread-local errno.
    const long vm_result = sys::vm_read(proc::pid, loc, 1, rem, 1);
    const int vm_error = raw_syscall_status::error(vm_result);
    long result = vm_result;
    long fallback_result = -1;
    int fallback_error = 0;
    bool used_fallback = false;
    if (proc::pm >= 0 && raw_syscall_status::fallback_allowed(vm_result, l)) {
        used_fallback = true;
        errno = 0;
        fallback_result = ::pread(proc::pm, b, l, static_cast<off_t>(a));
        fallback_error = fallback_result < 0 ? errno : 0;
        result = fallback_result;
    }

    if (result != static_cast<long>(l)) {
        static long long last_log = 0;
        if (diag::every(last_log, 10000)) {
            diag::log("MEMORY", "remote read failed pid=%d addr=0x%llx size=%zu "
                      "vm_result=%ld vm_errno=%d fallback=%d "
                      "fallback_result=%ld fallback_errno=%d",
                      proc::pid, (unsigned long long)a, l, vm_result,
                      vm_error, int(used_fallback), fallback_result, fallback_error);
        }
        std::memset(b, 0, l);
        return false;
    }

    scope.success = true;
    return true;
}

inline bool mem_write(uint64_t a, const void* b, size_t l) {
    auto& v2 = memv2::engine();
    v2.bind(proc::pid, proc::lib);
    struct IoScope {
        memv2::Engine& engine;
        size_t requested;
        bool success = false;
        std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
        ~IoScope() {
            const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - begin).count();
            engine.record_write(success, success ? requested : 0, uint64_t(micros));
        }
    } scope{v2, l};
    if (proc::pid <= 0 || !b || !addr_valid(a) || l == 0 ||
        l > 8 * 1024 * 1024 || a + l < a) return false;
#if defined(__aarch64__)
    if (proc::lib && (a < 0x100000000ULL || a >= 0x0001000000000000ULL)) return false;
#endif
    struct iovec loc[1];
    struct iovec rem[1];

    loc[0].iov_base = const_cast<void*>(b);
    loc[0].iov_len = l;
    rem[0].iov_base = reinterpret_cast<void*>(a);
    rem[0].iov_len = l;

    const long vm_result = sys::vm_write(proc::pid, loc, 1, rem, 1);
    const int vm_error = raw_syscall_status::error(vm_result);
    long result = vm_result;
    long fallback_result = -1;
    int fallback_error = 0;
    bool used_fallback = false;
    if (proc::pm_write >= 0 && raw_syscall_status::fallback_allowed(vm_result, l)) {
        used_fallback = true;
        errno = 0;
        fallback_result = ::pwrite(proc::pm_write, b, l, static_cast<off_t>(a));
        fallback_error = fallback_result < 0 ? errno : 0;
        result = fallback_result;
    }
    if (result != static_cast<long>(l)) {
        static long long last_write_log = 0;
        if (diag::every(last_write_log, 10000)) {
            diag::log("MEMORY", "remote write failed pid=%d addr=0x%llx size=%zu "
                      "vm_result=%ld vm_errno=%d fallback=%d "
                      "fallback_result=%ld fallback_errno=%d",
                      proc::pid, (unsigned long long)a, l, vm_result,
                      vm_error, int(used_fallback), fallback_result, fallback_error);
        }
        return false;
    }
    scope.success = true;
    return true;
}

template<typename T>
inline T rpm(uint64_t a) {
    T v{};
    mem_read(a, &v, sizeof(T));
    return v;
}

template<typename T>
inline bool wpm(uint64_t a, const T& d) {
    return mem_write(a, &d, sizeof(T));
}

// Check the already bound process directly. Scanning ALL of /proc for every
// foreground or frame-lifecycle check can stall rendering on busy phones.
// Read only /proc/<pid>/cmdline and require an exact package match.
inline bool pid_matches_command(int pid, const char* expected) {
    if (pid <= 0 || !expected || !*expected) return false;
    char path[64];
    const int n = std::snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
    if (n <= 0 || n >= static_cast<int>(sizeof(path))) return false;
    const int fd = sys::openat(AT_FDCWD, path, O_RDONLY);
    if (fd < 0) return false;
    char command[256]{};
    const long bytes = sys::read(fd, command, sizeof(command) - 1);
    sys::close(fd);
    if (bytes <= 0) return false;
    command[bytes] = '\0';
    const size_t want = std::strlen(expected);
    return want < static_cast<size_t>(bytes) &&
           std::memcmp(command, expected, want) == 0 && command[want] == '\0';
}

inline bool pid_matches_game(int pid) {
    return pid_matches_command(pid, "com.axlebolt.standoff2");
}

inline int get_pid() {
    int pfd = sys::openat(AT_FDCWD, oxorany("/proc"), O_RDONLY | O_DIRECTORY);
    if (pfd < 0) return -1;

    char buf[4096];

    while (true) {
        long nr = sys::getdents64(pfd, buf, sizeof(buf));
        if (nr <= 0) break;

        char* p = buf;
        while (p < buf + nr) {
            auto* e = reinterpret_cast<linux_dirent64*>(p);

            if (e->d_type == 4) {
                char* n = e->d_name;
                bool in = true;
                for (char* c = n; *c; c++) {
                    if (*c < '0' || *c > '9') { in = false; break; }
                }

                if (in && *n != '\0') {
                    int pid = 0;
                    for (char* c = n; *c; c++) pid = pid * 10 + (*c - '0');

                    char cp[256];
                    int ps = 0;

                    const char* ps_ = oxorany("/proc/");
                    while (*ps_) cp[ps++] = *ps_++;
                    for (char* c = n; *c; c++) cp[ps++] = *c;
                    const char* cs = oxorany("/cmdline");
                    while (*cs) cp[ps++] = *cs++;
                    cp[ps] = '\0';

                    int cfd = sys::openat(AT_FDCWD, cp, O_RDONLY);
                    if (cfd >= 0) {
                        char cmd[256] = {0};
                        long b = sys::read(cfd, cmd, sizeof(cmd) - 1);
                        sys::close(cfd);

                        if (b > 0) {
                            cmd[b] = '\0';

                            const char* tg = oxorany("com.axlebolt.standoff2");
                            int tl = 0;
                            while (tg[tl]) tl++;

                            bool exact = b >= tl;
                            for (int j = 0; exact && j < tl; ++j) exact = cmd[j] == tg[j];
                            exact = exact && cmd[tl] == '\0';
                            if (exact) {
                                sys::close(pfd);
                                return pid;
                            }
                        }
                    }
                }
            }

            if (e->d_reclen < 20 || p + e->d_reclen > buf + nr) break;
            p += e->d_reclen;
        }
    }

    sys::close(pfd);
    return -1;
}

inline uint64_t get_lib() {
    if (proc::pid <= 0) return 0;
    // Throttle: if /proc/maps was inaccessible, don't hammer it every tick.
    static long long last_maps_fail = 0;
    static int maps_fail_streak = 0;
    if (maps_fail_streak > 0) {
        const long long now = diag::now_ms();
        // Back off: 100ms after first fail, 500ms after 5, 2s after 20.
        const long long backoff = maps_fail_streak < 5 ? 100 : (maps_fail_streak < 20 ? 500 : 2000);
        if (now - last_maps_fail < backoff) return 0;
    }
    static long long last_report = 0;
    const bool report = diag::every(last_report, 2000);
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/maps", proc::pid);
    FILE* file = std::fopen(path, "r");
    if (!file) {
        last_maps_fail = diag::now_ms();
        ++maps_fail_streak;
        if (maps_fail_streak <= 3 || report)
            diag::log("ERROR", "cannot open %s for libunity discovery errno=%d (streak=%d)", path, errno, maps_fail_streak);
        return 0;
    }
    maps_fail_streak = 0;

    struct Segment { uint64_t begin, end, file_offset; char perms[5]; };
    std::vector<Segment> segments;
    std::vector<uint64_t> readable_starts;
    char line[1024];
    while (std::fgets(line, sizeof(line), file)) {
        unsigned long long begin = 0, end = 0, file_offset = 0;
        char perms[5]{};
        if (std::sscanf(line, "%llx-%llx %4s %llx", &begin, &end, perms, &file_offset) != 4 || end <= begin)
            continue;
        if (perms[0] == 'r') readable_starts.push_back(uint64_t(begin));
        if (!std::strstr(line, "libunity.so")) continue;
        Segment segment{uint64_t(begin), uint64_t(end), uint64_t(file_offset), {}};
        std::memcpy(segment.perms, perms, sizeof(segment.perms));
        segments.push_back(segment);
        if (report)
            diag::log("MAP", "libunity segment=%llx-%llx perms=%s fileOffset=0x%llx",
                      begin, end, perms, file_offset);
    }
    std::fclose(file);

    // Resolve named libunity mappings first: they are authoritative candidates
    // and do not require inspecting every unrelated ELF mapping at startup.
    for (const Segment& segment : segments) {
        if (segment.file_offset != 0 || segment.perms[0] != 'r') continue;
        if (elf_build_id_probe::matches(segment.begin,
                astra::offsets::kLibUnityBuildId,
                [](uint64_t a, void* out, size_t n) { return mem_read(a, out, n); })) {
            diag::log("LIBUNITY", "verified named build-id=%s base=0x%llx",
                      astra::offsets::kLibUnityBuildId,
                      (unsigned long long)segment.begin);
            return segment.begin;
        }
    }

    // During startup, the engine may not be mapped yet. A full fallback over
    // 1,800+ readable mappings pages in unrelated assets and pressures the
    // device at the worst possible moment. Defer that fallback, not the safe
    // named-library lookup above. Anonymous/APK engines remain supported.
    static int pending_pid = -1;
    static long long first_unnamed_ms = 0;
    if (pending_pid != proc::pid) {
        pending_pid = proc::pid;
        first_unnamed_ms = 0;
    }
    if (segments.empty()) {
        if (!first_unnamed_ms) first_unnamed_ms = diag::now_ms();
        if (lib_probe_policy::defer_unnamed_fallback(
                segments.size(), first_unnamed_ms, diag::now_ms())) {
            if (report)
                diag::log("LIBUNITY", "engine mapping not named yet; deferring exhaustive ELF search (readableStarts=%zu)",
                          readable_starts.size());
            return 0;
        }
    } else {
        first_unnamed_ms = 0;
    }

    // Prefer an exact build identity over unverified TypeInfo lookalikes.
    for (uint64_t candidate : readable_starts) {
        if (elf_build_id_probe::matches(candidate,
                astra::offsets::kLibUnityBuildId,
                [](uint64_t a, void* out, size_t n) { return mem_read(a, out, n); })) {
            diag::log("LIBUNITY", "verified build-id=%s base=0x%llx",
                      astra::offsets::kLibUnityBuildId,
                      (unsigned long long)candidate);
            return candidate;
        }
    }

    constexpr uint32_t kElfMagic = 0x464c457f;
    constexpr uint64_t kSignatureA = 0x6327AD0;
    constexpr uint64_t kSignatureB = 0x6327C50;
    constexpr uint32_t kExpectedA = 0x4ea36f18;
    constexpr uint32_t kExpectedB = 0x6e2adfca;
    for (const Segment& segment : segments) {
        uint32_t magic = 0;
        if (!mem_read(segment.begin, &magic, sizeof(magic)) || magic != kElfMagic) continue;
        uint32_t sig_a = 0, sig_b = 0;
        const bool read_a = mem_read(segment.begin + kSignatureA, &sig_a, sizeof(sig_a));
        const bool read_b = mem_read(segment.begin + kSignatureB, &sig_b, sizeof(sig_b));
        if (report)
            diag::log("INFO", "ELF base candidate=0x%llx signatures=%08x/%08x expected=%08x/%08x",
                      (unsigned long long)segment.begin, sig_a, sig_b, kExpectedA, kExpectedB);
        if (read_a && read_b && sig_a == kExpectedA && sig_b == kExpectedB) {
            diag::log("INFO", "validated Standoff2 1.1.0 libunity load bias=0x%llx",
                      (unsigned long long)segment.begin);
            return segment.begin;
        }
    }

    // Pathnames differ across extracted-library and base.apk deployments. If the
    // pathname route missed, inspect every readable mapping start for an ELF header;
    // exact code signatures keep this exhaustive fallback unambiguous.
    for (uint64_t candidate : readable_starts) {
        uint32_t magic = 0;
        if (!mem_read(candidate, &magic, sizeof(magic)) || magic != kElfMagic) continue;
        uint32_t sig_a = 0, sig_b = 0;
        if (mem_read(candidate + kSignatureA, &sig_a, sizeof(sig_a)) &&
            mem_read(candidate + kSignatureB, &sig_b, sizeof(sig_b)) &&
            sig_a == kExpectedA && sig_b == kExpectedB) {
            diag::log("INFO", "validated anonymous/APK libunity ELF base=0x%llx",
                      (unsigned long long)candidate);
            return candidate;
        }
    }

    // Some Android linkers omit the ELF header page from the visible pathname mapping.
    // Try both conventional and APK-relative calculations, but still require both exact
    // 1.0.0 ARM64 instruction signatures before accepting a candidate.
    std::vector<uint64_t> candidates;
    for (const Segment& segment : segments) {
        candidates.push_back(segment.begin);
        if (segment.begin >= segment.file_offset) candidates.push_back(segment.begin - segment.file_offset);
    }
    for (uint64_t candidate : candidates) {
        uint32_t sig_a = 0, sig_b = 0;
        if (mem_read(candidate + kSignatureA, &sig_a, sizeof(sig_a)) &&
            mem_read(candidate + kSignatureB, &sig_b, sizeof(sig_b)) &&
            sig_a == kExpectedA && sig_b == kExpectedB) {
            diag::log("INFO", "validated fallback libunity load bias=0x%llx", (unsigned long long)candidate);
            return candidate;
        }
    }
    // Preserve the actual mapped build identity for a useful mismatch report.
    // Do not derive offsets or activate features from this observation.
    if (report) {
        for (const Segment& segment : segments) {
            if (segment.file_offset != 0) continue;
            char observed_build_id[129]{};
            elf_build_id_probe::matches(segment.begin,
                astra::offsets::kLibUnityBuildId,
                [](uint64_t address, void* out, size_t n) {
                    return mem_read(address, out, n);
                }, observed_build_id, sizeof(observed_build_id));
            if (observed_build_id[0]) {
                diag::log("LIBUNITY", "mapped libunity build-id=%s expected=%s",
                          observed_build_id, astra::offsets::kLibUnityBuildId);
                break;
            }
        }
    }
    // Never accept an ELF solely because arbitrary data at TypeInfo RVAs
    // resembles metadata tokens. An unrelated mapping passed this heuristic
    // in the 1.0.181 session, producing invalid pointers and disabling the
    // entire scanner. A verified build-id or exact native signatures above
    // are required before game-specific offsets can be used.
    if (report)
        diag::log("LIBUNITY", "identity mismatch: expected_build_id=%s "
                  "namedSegments=%zu readableStarts=%zu; refusing unverified base; "
                  "obtain libunity.so from the installed game build",
                  astra::offsets::kLibUnityBuildId, segments.size(), readable_starts.size());

    return 0;
}

inline void init_mem() {
    if (proc::pid <= 0) return;
    if (proc::pm >= 0) sys::close(proc::pm);
    if (proc::pm_write >= 0) sys::close(proc::pm_write);
    proc::pm = -1;
    proc::pm_write = -1;

    char mp[64];
    int ps = 0;

    const char* ps_ = oxorany("/proc/");
    while (*ps_) mp[ps++] = *ps_++;

    int pid = proc::pid;
    char pds[16];
    int pl = 0;
    int tm = pid;
    while (tm > 0) { pds[pl++] = '0' + (tm % 10); tm /= 10; }
    for (int i = pl - 1; i >= 0; i--) mp[ps++] = pds[i];

    const char* ms = oxorany("/mem");
    while (*ms) mp[ps++] = *ms++;
    mp[ps] = '\0';

    proc::pm = sys::openat(AT_FDCWD, mp, O_RDONLY);
    // O_RDONLY cannot be used with pwrite: maintain an independent optional
    // handle, without giving up the read-only fallback when O_RDWR is denied.
    proc::pm_write = sys::openat(AT_FDCWD, mp, O_RDWR);
    diag::log(proc::pm >= 0 ? "INFO" : "WARN", "remote read fallback %s fd=%d",
              proc::pm >= 0 ? "ready" : "unavailable", proc::pm);
    diag::log(proc::pm_write >= 0 ? "INFO" : "WARN", "remote write fallback %s fd=%d",
              proc::pm_write >= 0 ? "ready" : "unavailable", proc::pm_write);
}

namespace game {
    inline int tick = 0;
    inline int fail_count = 0;
    inline int check_tick = 0;

    inline bool valid() {
        if (proc::pid <= 0) {
            game_reset::before_change();
            proc::pid = get_pid();
            if (proc::pid <= 0) {
                static long long last_pid_log = 0;
                if (diag::every(last_pid_log, 2000)) diag::log("WAIT", "process com.axlebolt.standoff2 not found");
                return false;
            }
            diag::log("INFO", "game process found pid=%d", proc::pid);
            init_mem();
        }

        if (proc::lib == 0) {
            // Repeated ELF/metadata discovery can be expensive. Polling at
            // frame-rate while loading previously caused large CPU spikes.
            static long long last_lib_probe_ms = 0;
            static int last_lib_probe_pid = -1;
            const long long now = diag::now_ms();
            if (last_lib_probe_pid == proc::pid &&
                last_lib_probe_ms && now - last_lib_probe_ms < 1000)
                return false;
            last_lib_probe_pid = proc::pid;
            last_lib_probe_ms = now;
            if (proc::pm < 0) init_mem();
            game_reset::before_change();
            proc::lib = get_lib();
            if (proc::lib != 0) {
                diag::log("INFO", "libunity.so base=0x%llx", (unsigned long long)proc::lib);
            } else {
                static long long last_lib_log = 0;
                if (diag::every(last_lib_log, 2000)) diag::log("WAIT", "libunity.so mapping not ready for pid=%d", proc::pid);
            }
            return false;
        }

        // Validate a KNOWN PID directly, every two seconds. A transient
        // cmdline read failure must not invalidate the entire game state.
        // Lifecycle ownership stays with main.cpp; never attach a new PID here.
        static int checked_pid = -1;
        static long long last_pid_check_ms = 0;
        static long long missing_since_ms = 0;
        const long long check_now = diag::now_ms();
        if (checked_pid != proc::pid) {
            checked_pid = proc::pid;
            last_pid_check_ms = 0;
            missing_since_ms = 0;
        }
        if (!last_pid_check_ms || check_now - last_pid_check_ms >= 2000) {
            last_pid_check_ms = check_now;
            if (pid_matches_game(proc::pid)) missing_since_ms = 0;
            else if (!missing_since_ms) {
                missing_since_ms = check_now;
                diag::log("PID", "direct check temporarily unavailable pid=%d; keeping session for grace period", proc::pid);
            }
        }
        if (missing_since_ms && check_now - missing_since_ms >= 5000) {
            // Main loop makes the final exit decision; avoid new reads against
            // a PID which has consistently failed identity validation.
            return false;
        }
        tick++;
        if (tick >= 60) {
            // Validate that libunity is still at the same address. A match
            // load/unload can remap it without changing the PID. Checking
            // the ELF magic at the cached base is cheap (one 4-byte read).
            {
                uint32_t magic = 0;
                if (!mem_read(proc::lib, &magic, sizeof(magic)) || magic != 0x464c457fu) {
                    diag::log("WARN", "libunity base 0x%llx no longer valid; re-scanning",
                              (unsigned long long)proc::lib);
                    uint64_t new_lib = get_lib();
                    if (new_lib && new_lib != proc::lib) {
                        game_reset::before_change();
                        proc::lib = new_lib;
                        game_reset::full();
                        diag::log("INFO", "libunity relocated to 0x%llx; full state reset",
                                  (unsigned long long)new_lib);
                    } else if (!new_lib) {
                        game_reset::before_change();
                        proc::lib = 0;
                        game_reset::full();
                        diag::log("WARN", "libunity disappeared; waiting for remap");
                        tick = 0;
                        return false;
                    }
                }
            }
            tick = 0;
        }

        return true;
    }

    inline void check_lib(uint64_t pm) {
        check_tick++;
        if (check_tick >= 60) {
            if (pm == 0) {
                fail_count++;
                if (fail_count >= 5) {
                    uint64_t lib = get_lib();
                    if (lib != 0 && lib != proc::lib) {
                        game_reset::before_change();
                        proc::lib = lib;
                        init_mem();
                        game_reset::full();
                        diag::log("INFO", "libunity changed to 0x%llx in check_lib; full state reset",
                                  (unsigned long long)lib);
                    }
                    fail_count = 3;
                }
            } else {
                fail_count = 0;
            }
            check_tick = 0;
        }
    }

    inline void init() {
        game_reset::before_change();
        proc::pid = get_pid();
        diag::log(proc::pid > 0 ? "INFO" : "WAIT", "initial process lookup pid=%d", proc::pid);
        if (proc::pid > 0) {
            init_mem();
            game_reset::before_change();
            proc::lib = get_lib();
            if (proc::lib != 0) {
                diag::log("INFO", "initial libunity.so base=0x%llx", (unsigned long long)proc::lib);
            }
        }
    }
}
