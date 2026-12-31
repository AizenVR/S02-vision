#include "native_anti_aim_probe.hpp"
#include "../game/anti_aim_target_contract.hpp"
#include "../game/offsets_authoritative_110.hpp"
#include "../other/memory.hpp"
#include "../other/diag.hpp"
#include <cstring>

namespace native_anti_aim_probe {
namespace {
constexpr long long kProbeIntervalMs = 3000;
long long next_probe = 0;
int tracked_pid = -1;
uint64_t tracked_base = 0;
const char* current = "Disabled";

void set_status(const char* next) {
    if (std::strcmp(current, next) == 0) return;
    current = next;
    diag::log("ANTIAIM", "hook_preflight=%s active=0", current);
}
bool remote_read(void*, uint64_t address, void* destination, std::size_t size) {
    return mem_read(address, destination, size);
}
}
void tick(bool requested) noexcept {
    if (!requested) {
        next_probe = 0;
        set_status("Disabled");
        return;
    }
    if (tracked_pid != proc::pid || tracked_base != proc::lib) {
        tracked_pid = proc::pid;
        tracked_base = proc::lib;
        next_probe = 0;
    }
    if (proc::pid <= 0 || !proc::lib) {
        set_status("Waiting for game library");
        return;
    }
    const auto now = diag::now_ms();
    if (next_probe && now < next_probe) return;
    next_probe = now + kProbeIntervalMs;

    // get_lib() may fall back to signatures. Verify the ELF build identity
    // independently before trusting any serializer RVA in this process.
    const bool build_verified = elf_build_id_probe::matches(
        proc::lib, astra::offsets::kLibUnityBuildId,
        [](uint64_t address, void* out, std::size_t size) {
            return mem_read(address, out, size);
        });
    if (!build_verified) {
        set_status("Game build mismatch / unknown");
        return;
    }
    switch (anti_aim_target::check_signatures(proc::lib, remote_read, nullptr)) {
        case anti_aim_target::Evidence::SignaturesMatch:
            set_status("Sites match; hook NOT installed");
            break;
        case anti_aim_target::Evidence::MismatchedInstructions:
            set_status("Serializer instructions mismatch");
            break;
        case anti_aim_target::Evidence::Unreadable:
            set_status("Serializer sites unreadable");
            break;
        default:
            set_status("Serializer preflight unavailable");
            break;
    }
}
const char* status() noexcept { return current; }
} // namespace native_anti_aim_probe
