// NexuraWare source port: experimental weapon-slot write, NOT player invisibility.
// Safeguards: limited work/frame, session and object guards, CAS read-back,
// conservative restoration. No anti-cheat bypass or unverified server claims.
#include "native_invisible.hpp"
#include "invisible_policy.hpp"
#include "visuals.hpp"
#include "../game/game.hpp"
#include "../ui/theme/theme.hpp"
#include "../game/player.hpp"
#include "../other/memory.hpp"
#include "../other/diag.hpp"
#include <string>
#include <utility>
#include <cstring>

namespace native_invisible {
namespace {
struct Owned {
    int pid{-1}; uint64_t lib{}, epoch{}, local{}, controller{}, klass{};
    uint32_t netid{};
    memv2::ObjectGuard actor{}, weaponry{};
    memv2::WriteReceipt receipt{};
};
Owned owned;
const char* state = "Disabled";
bool last_enabled = false;
long long next_probe = 0;
uint64_t candidate = 0;
uint8_t observed = 255;
int consistent = 0;

void reset_probe() noexcept {
    candidate = 0; observed = 255; consistent = 0; next_probe = 0;
}
void log_state(const char* message) noexcept {
    if (!state || std::strcmp(state, message) != 0) diag::log("INVISIBLE", "status=%s", message);
    state = message;
}
bool same_owner() {
    auto& e = memv2::engine();
    if (owned.epoch != e.epoch() || owned.pid <= 0 || owned.pid != proc::pid ||
        owned.lib == 0 || owned.lib != proc::lib || owned.local == 0 ||
        visuals::local_player_address() != owned.local) return false;
    uint32_t live_id = 0;
    if (!e.read_value(owned.local + v100::net_object_id, live_id) ||
        live_id != owned.netid || !live_id) return false;
    if (!e.validate_identity(owned.actor) || !e.validate_identity(owned.weaponry)) return false;
    uint64_t ptr = 0, type = 0;
    return e.read_value(owned.local + invisible_policy::kControllerOnPlayer, ptr) &&
           e.read_value(owned.controller, type) &&
           ptr == owned.controller && type == owned.klass;
}
void restore() noexcept {
    if (!owned.receipt.active) { owned = {}; return; }
    auto& e = memv2::engine();
    if (!same_owner()) {
        log_state("Restore not confirmed: owner/session changed");
        diag::log("INVISIBLE", "restore=unconfirmed reason=identity_or_epoch");
        owned = {}; return;
    }
    const auto result = e.restore_change(owned.receipt);
    if (result) {
        log_state("Restore confirmed");
        diag::log("INVISIBLE", "restore=confirmed");
    } else if (result.error == memv2::Error::Mismatch) {
        uint8_t current = 255;
        if (e.read_value(owned.receipt.address, current) &&
            !owned.receipt.original.empty() && current == owned.receipt.original.front()) {
            log_state("Already restored");
            diag::log("INVISIBLE", "restore=already_original");
        } else {
            log_state("Restore not confirmed: value changed");
            diag::log("INVISIBLE", "restore=unconfirmed reason=conflict");
        }
    } else {
        log_state("Restore not confirmed: I/O error");
        diag::log("INVISIBLE", "restore=unconfirmed error=%s", memv2::error_name(result.error));
    }
    owned = {};
}
}

void pause() noexcept {
    restore();
    last_enabled = false;
    reset_probe();
}

void tick(bool enabled, uint64_t local) noexcept {
    if (!enabled) {
        if (last_enabled || owned.receipt.active) {
            const bool had_write = owned.receipt.active;
            restore();
            if (!had_write) log_state("Disabled");
        }
        last_enabled = false;
        reset_probe();
        return;
    }
    last_enabled = true;
    auto& e = memv2::engine();
    // The engine itself owns backend checking. No duplicate raw writes here.
    e.bind(proc::pid, proc::lib);
    if (proc::pid <= 0 || !proc::lib || !invisible_policy::aligned_pointer(local) ||
        visuals::gameplay_paused()) {
        if (owned.receipt.active) restore();
        log_state("Waiting for valid local player");
        reset_probe(); return;
    }
    if (owned.receipt.active) {
        const long long now = diag::now_ms();
        if (now < next_probe) return;
        next_probe = now + 100;
        if (!same_owner()) {
            restore();
            log_state("Stopped: owner changed");
            return;
        }
        // Observe, do not continuously hammer the slot on every render frame.
        uint8_t current = 255;
        if (!e.read_value(owned.receipt.address, current) ||
            current != invisible_policy::kRequestedSlot) {
            log_state("Stopped: slot changed externally");
            // The receipt remains, and a safe CAS restore may be attempted on OFF.
            return;
        }
        log_state("Write verified; visual effect unconfirmed");
        return;
    }
    const long long now = diag::now_ms();
    if (now < next_probe) return;
    next_probe = now + 80; // max 12.5 probes/s, never scan the entire process
    uint32_t netid = 0;
    uint64_t ctrl = 0, klass = 0;
    uint8_t slot = 255;
    if (!e.read_value(local + v100::net_object_id, netid) ||
        !e.read_value(local + invisible_policy::kControllerOnPlayer, ctrl) ||
        !invisible_policy::aligned_pointer(ctrl) ||
        !e.read_value(ctrl, klass) ||
        !invisible_policy::aligned_pointer(klass) ||
        !e.read_value(ctrl + invisible_policy::kSlotOnController, slot) ||
        !invisible_policy::candidate(local, ctrl, klass, netid, slot) ||
        !player::local(local)) {
        log_state("Blocked: missing/invalid controller or slot");
        reset_probe(); next_probe = now + 500;
        return;
    }
    // Avoid the known conflicting class in the project's verified profile:
    // player+0x88 there references ake::visibility (qdp), not weaponry.
    std::string type, ns;
    if (!il2cpp::klass_identity(klass, type, ns) || type.empty() || type == "qdp") {
        log_state("Blocked: class is visibility or not identifiable");
        reset_probe(); next_probe = now + 1000;
        return;
    }
    if (candidate != ctrl || observed != slot) {
        candidate = ctrl; observed = slot; consistent = 1;
        log_state("Checking stable weapon slot");
        return;
    }
    if (++consistent < 3) return;
    if (slot == invisible_policy::kRequestedSlot) {
        log_state("Slot already equals 10; no owned write");
        return;
    }
    Owned staged;
    staged.pid = proc::pid;
    staged.lib = proc::lib;
    staged.epoch = e.epoch();
    staged.local = local;
    staged.netid = netid;
    staged.controller = ctrl;
    staged.klass = klass;
    if (!e.capture_identity(local + v100::net_object_id, sizeof(netid), staged.actor) ||
        !e.capture_identity(ctrl, sizeof(klass), staged.weaponry)) {
        log_state("Blocked: object identity changed");
        reset_probe(); return;
    }
    // CAS + read-back: genuine external process write, not a simulated toggle.
    const uint8_t desired = invisible_policy::kRequestedSlot;
    const auto wr = e.apply_change(ctrl + invisible_policy::kSlotOnController,
                                   &slot, &desired, sizeof(slot), staged.receipt);
    if (!wr) {
        log_state("Write rejected or failed");
        diag::log("INVISIBLE", "write=failed reason=%s", memv2::error_name(wr.error));
        reset_probe(); return;
    }
    owned = std::move(staged);
    log_state("Write verified; visual effect unconfirmed");
    diag::log("INVISIBLE", "write=verified class=%s initial_slot=%u new_slot=%u "
                           "server_effect=unverified", type.c_str(), unsigned(slot), unsigned(desired));
}
const char* status() noexcept { return state; }
} // namespace native_invisible
