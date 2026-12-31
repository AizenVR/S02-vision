// ================================================================================
// Source code from @imguisource_bot
// Primary: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Secondary: t.me/il2cpp_src (shit src)
// ================================================================================
//
// Diagnostics. Every diag::log() record goes to stdout (the adb shell) AND to
// a file under /data/local/tmp, so a session can be inspected after the fact
// without having had a shell attached while it ran.
//
// Writes go through write(2) on an O_APPEND descriptor: no stdio buffering, so
// a record is on disk the moment it is produced. That is the whole point here
// - a buffered log loses exactly the last few lines, which are the ones that
// matter when something dies.

#pragma once

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <ctime>
#include <algorithm>
#include <csignal>
#include <mutex>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

namespace diag {

#ifndef VISION_DIAG_LOG_PATH
#define VISION_DIAG_LOG_PATH "/data/local/tmp/VISION.log"
#endif
#ifndef VISION_DIAG_LOG_PATH_OLD
#define VISION_DIAG_LOG_PATH_OLD "/data/local/tmp/VISION.log.1"
#endif
inline constexpr char kLogPath[]    = VISION_DIAG_LOG_PATH;
inline constexpr char kLogPathOld[] = VISION_DIAG_LOG_PATH_OLD;
// Rotated at 8 MiB, one generation kept: enough for a long session, bounded
// so a loop in a log line cannot fill the device.
inline constexpr long kLogMaxBytes = 8L * 1024 * 1024;

inline volatile std::sig_atomic_t g_log_fd = -1;
inline bool g_log_tried = false;
inline long long g_start_ms = 0;
inline std::size_t g_log_bytes = 0;
inline std::mutex g_log_mutex; // Ordinary logging is serialized across workers.

inline long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline bool every(long long& last, long long interval_ms) {
    const long long now = now_ms();
    if (now - last < interval_ms) return false;
    last = now;
    return true;
}

inline void rotate_if_large() {
    struct stat st {};
    if (::stat(kLogPath, &st) == 0 && st.st_size >= kLogMaxBytes) {
        ::unlink(kLogPathOld);
        ::rename(kLogPath, kLogPathOld);
    }
}

inline int log_fd() {
    if (g_log_fd >= 0) return g_log_fd;
    if (g_log_tried) return -1;          // one attempt; a read-only /data is not retried per line
    g_log_tried = true;
    rotate_if_large();
    g_log_fd = ::open(kLogPath, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (g_log_fd >= 0) {
        struct stat opened{};
        g_log_bytes = ::fstat(g_log_fd, &opened) == 0 && opened.st_size > 0
                    ? static_cast<std::size_t>(opened.st_size) : 0;
        ::fchmod(g_log_fd, 0644);        // readable by a file manager, not only by root
        if (!g_start_ms) g_start_ms = now_ms();
    }
    return g_log_fd;
}

inline void write_all(int fd, const char* data, size_t len) {
    while (len > 0) {
        const ssize_t n = ::write(fd, data, len);
        if (n <= 0) return;              // never spin on a full or broken sink
        data += n;
        len -= size_t(n);
    }
}

inline void log(const char* level, const char* format, ...) {
    std::lock_guard<std::mutex> guard(g_log_mutex);
    char body[1536];
    va_list args;
    va_start(args, format);
    int used = std::vsnprintf(body, sizeof(body), format, args);
    va_end(args);
    if (used < 0) return;
    if (used >= static_cast<int>(sizeof(body))) used = sizeof(body) - 1;

    // Wall clock so records line up with logcat, plus uptime for intervals.
    char stamp[32] = "--:--:--.---";
    struct timespec ts {};
    if (::clock_gettime(CLOCK_REALTIME, &ts) == 0) {
        struct tm tmv {};
        if (::localtime_r(&ts.tv_sec, &tmv))
            std::snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d.%03d",
                          tmv.tm_hour, tmv.tm_min, tmv.tm_sec, int(ts.tv_nsec / 1000000));
    }
    if (!g_start_ms) g_start_ms = now_ms();

    char line[1664];
    int n = std::snprintf(line, sizeof(line), "%s +%7lldms [%s] %s\n",
                          stamp, now_ms() - g_start_ms, level, body);
    if (n < 0) return;
    if (n >= static_cast<int>(sizeof(line))) n = sizeof(line) - 1;

    // Console style only; the persistent log keeps its plain text records.
    char console[1792];
    const bool status = std::strcmp(level, "STATUS") == 0;
    static const bool use_color = []() {
        const char* no_color = std::getenv("NO_COLOR");
        const char* al_no_color = std::getenv("AL_NO_COLOR");
        return !(no_color && *no_color) &&
               !(al_no_color && std::strcmp(al_no_color, "1") == 0);
    }();
    const char* green = use_color ? "\x1b[1;32m" : "";
    const char* white = use_color ? "\x1b[1;37m" : "";
    const char* reset = use_color ? "\x1b[0m" : "";
    const int console_n = status
        ? std::snprintf(console, sizeof(console), "%s[+]%s %s%s\n", green, white, body, reset)
        : std::snprintf(console, sizeof(console), "%s[+]%s [%s] %s%s\n", green, white, level, body, reset);
    // STDOUT is O_NONBLOCK: console output must never stall the overlay.
    if (console_n > 0) {
        const size_t console_len = static_cast<size_t>(console_n) < sizeof(console)
                                 ? static_cast<size_t>(console_n) : sizeof(console) - 1;
        (void)::write(STDOUT_FILENO, console, console_len);
    }
    int fd = log_fd();
    // Rotation during a session, not only at the next process launch. All
    // regular writers hold the same mutex; the crash handler remains lock-free.
    if (fd >= 0 && g_log_bytes + static_cast<std::size_t>(n) >
                       static_cast<std::size_t>(kLogMaxBytes)) {
        ::close(fd);
        g_log_fd = -1;
        ::unlink(kLogPathOld);
        (void)::rename(kLogPath, kLogPathOld);
        g_log_tried = false;
        fd = log_fd();
    }
    if (fd >= 0) {
        write_all(fd, line, size_t(n));
        g_log_bytes += static_cast<std::size_t>(n);
    }
}

// ---------------------------------------------------------------------------
// Crash capture
// ---------------------------------------------------------------------------
// Runs inside a signal handler, so it uses write(2) and hand-rolled formatting
// only - no snprintf, no malloc, nothing that can take a lock the faulting
// thread already holds.

inline void raw(const char* s) {
    const int fd = g_log_fd;             // already-open fd only; no open() in a handler
    const size_t len = std::strlen(s);
    (void)::write(STDERR_FILENO, s, len);
    if (fd >= 0) write_all(fd, s, len);
}

inline void raw_hex(unsigned long long v) {
    char buf[19] = "0x";
    int i = 2;
    bool started = false;
    for (int shift = 60; shift >= 0; shift -= 4) {
        const unsigned digit = unsigned((v >> shift) & 0xF);
        if (!digit && !started && shift) continue;
        started = true;
        buf[i++] = char(digit < 10 ? '0' + digit : 'a' + digit - 10);
    }
    if (!started) buf[i++] = '0';
    buf[i] = '\0';
    raw(buf);
}

inline const char* signal_name(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV (bad memory access)";
        case SIGBUS:  return "SIGBUS (misaligned or unmapped)";
        case SIGABRT: return "SIGABRT (abort)";
        case SIGFPE:  return "SIGFPE (arithmetic)";
        case SIGILL:  return "SIGILL (illegal instruction)";
        default:      return "signal";
    }
}

extern "C" inline void crash_handler(int sig, siginfo_t* info, void* /*context*/) {
    raw("\n==== VISION CRASH ====\nsignal: ");
    raw(signal_name(sig));
    raw("\nfault address: ");
    raw_hex(info ? (unsigned long long)(uintptr_t)info->si_addr : 0ull);
    raw("\ntid: ");
    raw_hex((unsigned long long)::gettid());
    raw("\n=======================\n");
    // Hand back to the default action so the OS still produces its tombstone.
    ::signal(sig, SIG_DFL);
    ::raise(sig);
}

inline void install_crash_handler() {
    (void)log_fd();                       // open before a fault can happen
    struct sigaction sa {};
    sa.sa_sigaction = crash_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
    for (int sig : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL})
        ::sigaction(sig, &sa, nullptr);
}

// One header per session, so a log with several runs in it stays readable.
inline void banner(const char* build) {
    (void)log_fd();
    const int fd = g_log_fd;
    if (fd >= 0) write_all(fd, "\n", 1);
    log("BOOT", "================ session start ================");
    log("BOOT", "%s", build);
    log("BOOT", "pid=%d log=%s", (int)::getpid(), kLogPath);
}

inline void close_log() {
    std::lock_guard<std::mutex> guard(g_log_mutex);
    if (g_log_fd >= 0) { ::close(g_log_fd); g_log_fd = -1; }
    g_log_bytes = 0;
}

} // namespace diag
