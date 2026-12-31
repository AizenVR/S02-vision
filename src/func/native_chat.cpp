
// ================================================================================
// Source provider: @imguisource_bot
// Channel: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Channel: t.me/il2cpp_src (shit src 🧨)
// ================================================================================

// C++17 | VISION ARM64 | Curtis chat runtime adaptation.
#include "native_chat.hpp"

#include "../game/game.hpp"
#include "../func/native_engine_call.hpp"
#include "../ui/cfg.hpp"
#include "../ui/chat_interval.hpp"
#include "../func/curtis_silent_runtime.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <sys/mman.h>
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <mutex>
#include <sys/resource.h>
#include <sys/syscall.h>

namespace native_chat {
namespace {

// These RVAs are valid only for v100::libunity_build_id. They were checked
// against the installed ARM64 libunity.so and the supplied IL2CPP metadata.
namespace build_69815f2befe135c2 {
inline constexpr uint64_t send_all_rva = 0x87A1DAC;
inline constexpr uint64_t send_team_rva = 0x87A1F28;
inline constexpr uint64_t string_ctor_rva = 0x688618C;
inline constexpr uint64_t chat_world_field = 0x10;
inline constexpr size_t scratch_size = 4096;
inline constexpr size_t max_utf16_units = 240;
inline constexpr long long minimum_interval_ms = chat_interval::minimum_ms;
}

struct context {
    int pid = -1;
    uint64_t lib = 0;
    uint64_t world = 0;
    uint64_t local = 0;
    uint64_t epoch = 0;

    bool same_service_context(const context& other) const
    {
        return pid == other.pid && lib == other.lib && world == other.world && epoch == other.epoch;
    }
};

context active_context{};
uint64_t chat_object = 0;
uint64_t remote_scratch = 0;
int scratch_pid = -1;
uint64_t scratch_lib = 0;
long long next_send_ms = 0;
long long next_scan_ms = 0;
const char* current_status = "Disabled";

std::thread discovery_thread;
std::atomic<bool> discovery_cancel{false};
std::atomic<bool> discovery_done{false};
std::mutex discovery_mutex;
context discovery_result_context{};
uint64_t discovery_result_object = 0;

bool target_alive(int pid) {
    return pid > 0 && (::kill(pid, 0) == 0 || errno == EPERM);
}

bool supported_build() {
    return proc::pid > 0 && proc::lib &&
        elf_build_id_probe::matches(proc::lib, astra::offsets::kLibUnityBuildId,
            [](uint64_t address, void* buffer, size_t length) {
                return mem_read(address, buffer, length);
            });
}

bool live_identity(const context& expected) {
    return expected.pid > 0 && expected.lib && expected.epoch &&
           proc::pid == expected.pid && proc::lib == expected.lib &&
           memv2::engine().epoch() == expected.epoch && target_alive(expected.pid) &&
           supported_build();
}

bool valid_local(const context& expected) {
    if (!obj_ptr(expected.local) || !obj_ptr(expected.world) || !live_identity(expected))
        return false;
    uint64_t klass = 0, world = 0;
    uint8_t local = 0;
    const auto player_class = class_at(v100::player_typeinfo);
    return player_class &&
           mem_read(expected.local, &klass, sizeof(klass)) && klass == player_class &&
           mem_read(expected.local + v100::player_world, &world, sizeof(world)) &&
           world == expected.world &&
           mem_read(expected.local + v100::player_local, &local, sizeof(local)) && local != 0;
}

bool valid_chat_object(uint64_t candidate, uint64_t world) {
    if (!obj_ptr(candidate) || !obj_ptr(world)) return false;
    uint64_t klass = 0, name_pointer = 0, owner = 0;
    char klass_name[4]{};
    return mem_read(candidate, &klass, sizeof(klass)) && obj_ptr(klass) &&
           mem_read(klass + 0x188, &name_pointer, sizeof(name_pointer)) &&
           obj_ptr(name_pointer) && mem_read(name_pointer, klass_name, sizeof(klass_name)) &&
           std::memcmp(klass_name, "njf", sizeof(klass_name)) == 0 &&
           mem_read(candidate + build_69815f2befe135c2::chat_world_field, &owner, sizeof(owner)) &&
           owner == world;
}

bool module_range(uint64_t rva, size_t size)
{
    return rva >= v100::text_begin && rva <= v100::text_end &&
           size <= v100::text_end - rva && proc::lib <= UINT64_MAX - rva;
}

bool check_method_signatures()
{
    constexpr std::array<uint32_t, 4> send_signature{
        0xF81D0FFE, 0xA90157F6, 0xA9024FF4, 0xD0024956
    };
    constexpr std::array<uint32_t, 2> string_signature{
        0xA9BE57FE, 0xA9014FF4
    };
    const auto matches = [&](uint64_t rva, const uint32_t* expected, size_t count) {
        if (!module_range(rva, count * sizeof(uint32_t)))
            return false;
        std::array<uint32_t, 4> bytes{};
        if (!mem_read(proc::lib + rva, bytes.data(), count * sizeof(uint32_t)))
            return false;
        return std::memcmp(bytes.data(), expected, count * sizeof(uint32_t)) == 0;
    };

    return matches(build_69815f2befe135c2::send_all_rva, send_signature.data(), send_signature.size()) &&
           matches(build_69815f2befe135c2::send_team_rva, send_signature.data(), send_signature.size()) &&
           matches(build_69815f2befe135c2::string_ctor_rva, string_signature.data(), string_signature.size());
}

bool utf8_to_utf16(std::string_view input, std::vector<uint16_t>& output)
{
    output.clear();
    if (input.empty() || input.size() > sizeof(cfg::chat::message) - 1)
        return false;

    for (size_t index = 0; index < input.size();) {
        const uint8_t first = static_cast<uint8_t>(input[index++]);
        uint32_t codepoint = 0;
        size_t continuation_count = 0;
        if (first <= 0x7F) {
            codepoint = first;
        } else if (first >= 0xC2 && first <= 0xDF) {
            codepoint = first & 0x1F;
            continuation_count = 1;
        } else if (first >= 0xE0 && first <= 0xEF) {
            codepoint = first & 0x0F;
            continuation_count = 2;
        } else if (first >= 0xF0 && first <= 0xF4) {
            codepoint = first & 0x07;
            continuation_count = 3;
        } else {
            return false;
        }

        if (index + continuation_count > input.size())
            return false;
        for (size_t part = 0; part < continuation_count; ++part) {
            const uint8_t next = static_cast<uint8_t>(input[index++]);
            if ((next & 0xC0) != 0x80)
                return false;
            codepoint = (codepoint << 6) | (next & 0x3F);
        }

        if ((continuation_count == 1 && codepoint < 0x80) ||
            (continuation_count == 2 && codepoint < 0x800) ||
            (continuation_count == 3 && codepoint < 0x10000) ||
            codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF) ||
            codepoint < 0x20 || codepoint == 0x7F)
            return false;

        if (codepoint <= 0xFFFF) {
            output.push_back(static_cast<uint16_t>(codepoint));
        } else {
            codepoint -= 0x10000;
            output.push_back(static_cast<uint16_t>(0xD800 + (codepoint >> 10)));
            output.push_back(static_cast<uint16_t>(0xDC00 + (codepoint & 0x3FF)));
        }
        if (output.size() > build_69815f2befe135c2::max_utf16_units)
            return false;
    }
    return !output.empty();
}

bool mapped_writable(uint64_t address, size_t size, int pid)
{
    if (!size || address > UINT64_MAX - size || pid <= 0)
        return false;
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE* file = std::fopen(path, "r");
    if (!file)
        return false;
    char line[1024];
    bool found = false;
    while (std::fgets(line, sizeof(line), file)) {
        unsigned long long begin = 0, end = 0;
        char permissions[5]{};
        if (std::sscanf(line, "%llx-%llx %4s", &begin, &end, permissions) == 3 &&
            permissions[0] == 'r' && permissions[1] == 'w' && address >= begin && address + size <= end) {
            found = true;
            break;
        }
    }
    std::fclose(file);
    return found;
}

bool ensure_scratch(native_engine_call::session& call, const context& expected)
{
    if (scratch_pid != expected.pid || scratch_lib != expected.lib) {
        remote_scratch = 0;
        scratch_pid = expected.pid;
        scratch_lib = expected.lib;
    }
    if (remote_scratch)
        return mapped_writable(remote_scratch, build_69815f2befe135c2::scratch_size, expected.pid);

    const uint64_t mmap_function = native_engine_call::libc_function("mmap");
    uint64_t allocated = 0;
    if (!mmap_function || !call.call(mmap_function,
            {0, build_69815f2befe135c2::scratch_size, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS, uint64_t(-1), 0}, allocated) ||
        !obj_ptr(allocated) || !mapped_writable(allocated, build_69815f2befe135c2::scratch_size, expected.pid))
        return false;

    remote_scratch = allocated;
    return true;
}

bool verify_managed_string(uint64_t string_object, const std::vector<uint16_t>& expected)
{
    if (!obj_ptr(string_object) || expected.empty())
        return false;
    int32_t length = 0;
    if (!mem_read(string_object + 0x10, &length, sizeof(length)) || length != static_cast<int32_t>(expected.size()))
        return false;
    std::vector<uint16_t> observed(expected.size());
    return mem_read(string_object + 0x14, observed.data(), observed.size() * sizeof(uint16_t)) && observed == expected;
}

bool send_message(const context& expected, std::string_view text)
{
    std::vector<uint16_t> utf16;
    if (!utf8_to_utf16(text, utf16) || !live_identity(expected) || !valid_local(expected) ||
        !valid_chat_object(chat_object, expected.world) || !check_method_signatures())
        return false;

    // The shot debugger and UnityMain native-call transport cannot own the
    // same target thread concurrently. Do not detach the shot debugger here.
    if (cfg::silent::enabled) {
        current_status = "Silent Aim active; chat paused";
        return false;
    }

    native_engine_call::session call;
    if (!call.ready || !ensure_scratch(call, expected) || !live_identity(expected))
        return false;
    if (!mem_write(remote_scratch, utf16.data(), utf16.size() * sizeof(uint16_t)))
        return false;

    uint64_t managed_string = 0;
    if (!call.unity(build_69815f2befe135c2::string_ctor_rva,
                    {remote_scratch, 0, static_cast<uint64_t>(utf16.size())}, managed_string) ||
        !verify_managed_string(managed_string, utf16) || !live_identity(expected) ||
        !valid_local(expected) || !valid_chat_object(chat_object, expected.world))
        return false;

    const uint64_t send_rva = cfg::chat::channel == 1
        ? build_69815f2befe135c2::send_team_rva
        : build_69815f2befe135c2::send_all_rva;
    uint64_t ignored = 0;
    return call.unity(send_rva, {chat_object, managed_string}, ignored) && live_identity(expected);
}

uint64_t discover_chat_object(const context& key)
{
    ::setpriority(PRIO_PROCESS, static_cast<id_t>(::syscall(SYS_gettid)), 10);
    if (proc::pid != key.pid || proc::lib != key.lib || !supported_build() ||
        memv2::engine().epoch() != key.epoch || !target_alive(key.pid))
        return 0;

    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/mem", key.pid);
    const int memory_fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (memory_fd < 0)
        return 0;
    std::snprintf(path, sizeof(path), "/proc/%d/maps", key.pid);
    FILE* maps = std::fopen(path, "r");
    if (!maps) {
        ::close(memory_fd);
        return 0;
    }

    constexpr size_t chunk_size = 1024 * 1024;
    constexpr size_t overlap = 7 * sizeof(uint64_t);
    std::vector<uint64_t> words(chunk_size / sizeof(uint64_t) + 7);
    uint64_t result = 0;
    uint64_t scanned = 0;
    const long long scan_started = diag::now_ms();
    char line[1024];
    while (!discovery_cancel.load(std::memory_order_relaxed) && std::fgets(line, sizeof(line), maps)) {
        unsigned long long begin = 0, end = 0;
        char permissions[5]{};
        if (std::sscanf(line, "%llx-%llx %4s", &begin, &end, permissions) != 3 ||
            permissions[0] != 'r' || permissions[1] != 'w' || end <= begin ||
            end - begin > 512ULL * 1024 * 1024 || std::strstr(line, ".so") || std::strstr(line, "/dev/") ||
            std::strstr(line, "[stack"))
            continue;

        uint64_t cursor = begin;
        while (cursor < end && !discovery_cancel.load(std::memory_order_relaxed)) {
            if (scanned >= 2ULL * 1024 * 1024 * 1024 || diag::now_ms() - scan_started > 20000 ||
                proc::pid != key.pid || proc::lib != key.lib || memv2::engine().epoch() != key.epoch ||
                !target_alive(key.pid))
                break;
            const size_t bytes = static_cast<size_t>(std::min<uint64_t>(end - cursor, chunk_size)) & ~size_t(7);
            if (bytes <= overlap)
                break;
            const ssize_t read = ::pread(memory_fd, words.data(), bytes, static_cast<off_t>(cursor));
            if (read == static_cast<ssize_t>(bytes)) {
                const size_t count = bytes / sizeof(uint64_t);
                scanned += bytes;
                for (size_t index = 0; index + 8 <= count; ++index) {
                    if (words[index + 1] != 0 || words[index + 2] != key.world ||
                        !obj_ptr(words[index]))
                        continue;
                    bool fields_plausible = true;
                    for (size_t field = 3; field < 8; ++field)
                        fields_plausible = fields_plausible && obj_ptr(words[index + field]);
                    if (!fields_plausible)
                        continue;
                    const uint64_t candidate = cursor + index * sizeof(uint64_t);
                    if (valid_chat_object(candidate, key.world)) {
                        result = candidate;
                        break;
                    }
                }
            }
            if (result)
                break;
            if (bytes <= overlap)
                break;
            cursor += bytes - overlap;
            ::usleep(1500);
        }
        if (result)
            break;
    }

    std::fclose(maps);
    ::close(memory_fd);
    diag::log("CHAT", "discovery scanned=%.1f MiB world=0x%llx object=0x%llx cancelled=%d",
              double(scanned) / 1048576.0, static_cast<unsigned long long>(key.world),
              static_cast<unsigned long long>(result), discovery_cancel.load() ? 1 : 0);
    return discovery_cancel.load() ? 0 : result;
}

void start_discovery(const context& key)
{
    if (discovery_thread.joinable())
        return;
    discovery_cancel.store(false, std::memory_order_relaxed);
    discovery_done.store(false, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(discovery_mutex);
        discovery_result_context = {};
        discovery_result_object = 0;
    }
    try {
        discovery_thread = std::thread([key] {
            uint64_t found = 0;
            try {
                found = discover_chat_object(key);
            } catch (...) {
                diag::log("CHAT", "chat service discovery failed due to an allocation or runtime error");
            }
            {
                std::lock_guard<std::mutex> lock(discovery_mutex);
                discovery_result_context = key;
                discovery_result_object = found;
            }
            discovery_done.store(true, std::memory_order_release);
        });
    } catch (...) {
        current_status = "Chat discovery unavailable";
        diag::log("CHAT", "could not start chat service discovery worker");
    }
}

void poll_discovery(const context& key)
{
    if (!discovery_thread.joinable() || !discovery_done.load(std::memory_order_acquire))
        return;
    discovery_thread.join();
    context result_context{};
    uint64_t result = 0;
    {
        std::lock_guard<std::mutex> lock(discovery_mutex);
        result_context = discovery_result_context;
        result = discovery_result_object;
    }
    discovery_done.store(false, std::memory_order_relaxed);
    if (result && result_context.same_service_context(key) && valid_chat_object(result, key.world))
        chat_object = result;
}

void release_remote_scratch()
{
    if (!remote_scratch || scratch_pid != proc::pid || scratch_lib != proc::lib || !supported_build() ||
        !target_alive(scratch_pid)) {
        remote_scratch = 0;
        return;
    }
    native_engine_call::session call;
    const uint64_t munmap_function = native_engine_call::libc_function("munmap");
    uint64_t result = 0;
    if (call.ready && munmap_function &&
        call.call(munmap_function, {remote_scratch, build_69815f2befe135c2::scratch_size}, result) && result == 0)
        diag::log("CHAT", "released remote UTF-16 scratch buffer");
    remote_scratch = 0;
}

} // namespace

void tick(uint64_t world, uint64_t local_player)
{
    if (!cfg::chat::enabled) {
        pause();
        return;
    }
    if (cfg::silent::enabled) {
        discovery_cancel.store(true, std::memory_order_relaxed);
        current_status = "Silent Aim active; chat paused";
        return;
    }
    if (!supported_build()) {
        discovery_cancel.store(true, std::memory_order_relaxed);
        current_status = "Build unavailable";
        return;
    }
    cfg::chat::interval = chat_interval::seconds(cfg::chat::interval);
    cfg::chat::channel = std::clamp(cfg::chat::channel, 0, 1);
    cfg::chat::message[sizeof(cfg::chat::message) - 1] = '\0';

    const context key{proc::pid, proc::lib, world, local_player,
                      memv2::engine().epoch()};
    if (!active_context.same_service_context(key)) {
        discovery_cancel.store(true, std::memory_order_relaxed);
        chat_object = 0;
        next_send_ms = 0;
        next_scan_ms = 0;
    }
    active_context = key;

    if (!valid_local(key)) {
        current_status = "Waiting for local player";
        return;
    }
    if (cfg::chat::message[0] == '\0') {
        discovery_cancel.store(true, std::memory_order_relaxed);
        current_status = "Enter a message";
        return;
    }

    poll_discovery(key);
    if (chat_object && !valid_chat_object(chat_object, key.world))
        chat_object = 0;

    const long long now = diag::now_ms();
    if (!chat_object) {
        current_status = "Finding chat service";
        if (!discovery_thread.joinable() && now >= next_scan_ms) {
            next_scan_ms = now + 10000;
            start_discovery(key);
        }
        return;
    }

    if (now < next_send_ms)
        return;

    const std::string message(cfg::chat::message,
        strnlen(cfg::chat::message, sizeof(cfg::chat::message)));
    current_status = "Sending";
    if (send_message(key, message)) {
        const long long interval = chat_interval::milliseconds(cfg::chat::interval);
        next_send_ms = diag::now_ms() + std::max(interval, build_69815f2befe135c2::minimum_interval_ms);
        current_status = "Message sent";
        diag::log("CHAT", "sent channel=%s bytes=%zu", cfg::chat::channel == 1 ? "team" : "all", message.size());
    } else {
        next_send_ms = diag::now_ms() + 5000;
        if (std::strcmp(current_status, "Silent aim busy; retrying") != 0)
            current_status = "Chat send failed; retrying";
        diag::log("CHAT", "send failed or unavailable world=0x%llx", static_cast<unsigned long long>(key.world));
    }
}

void pause()
{
    discovery_cancel.store(true, std::memory_order_relaxed);
    next_send_ms = 0;
    current_status = "Disabled";
}

void shutdown()
{
    discovery_cancel.store(true, std::memory_order_relaxed);
    if (discovery_thread.joinable())
        discovery_thread.join();
    release_remote_scratch();
    chat_object = 0;
    active_context = {};
    current_status = "Disabled";
}

const char* status()
{
    return current_status;
}

} // namespace native_chat
