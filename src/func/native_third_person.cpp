// Adapted from the supplied "3 лицо(1).zip" implementation.
// Original source credit: @imguisource_bot / @ImGui_Source_FIXNEY / @il2cpp_src.
// Uses the current project's verified IL2CPP class-name reader instead of
// incompatible legacy v100::class_name/class_namespace constants.
#include "native_third_person.hpp"
#include "../ui/theme/theme.hpp"
#include "../game/player.hpp"
#include "../game/game.hpp"
#include "../other/diag.hpp"
#include "../other/memory.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>

namespace native_third_person {
namespace {
struct Mode {
    uint64_t object{};
    uint64_t klass{};
    int offset{};
    uint8_t original{};
    bool owned{};
    memv2::WriteReceipt receipt{};
};
struct Snapshot {
    int pid{-1};
    uint64_t base{}, local{}, eml{}, driver{}, state{}, camera{}, native{};
    uint32_t net_id{};
    int instance{};
    Vector3 original{}, written{};
    bool offset_owned{};
    memv2::WriteReceipt offset_receipt{};
    memv2::ObjectGuard actor_guard{}, driver_guard{};
    bool dirty_owned{};
    memv2::WriteReceipt dirty_receipt{};
    uint8_t dirty_original{};
    uint64_t dirty_object{}, dirty_klass{};
    std::array<Mode, 7> modes{};
    size_t modes_count{};
};
Snapshot saved;
bool running = false;
const char* message = "Disabled";
bool restoration_warning = false;
long long last_camera_write_ms = 0;
long long next_bind_ms = 0;

bool class_named(uint64_t object, const char* expected) {
    if (!plausible(object) || (object & 7)) return false;
    const uint64_t klass = rpm<uint64_t>(object);
    if (!plausible(klass) || (klass & 7)) return false;
    std::string name, ns;
    return il2cpp::klass_identity(klass, name, ns) && name == expected;
}

// Component enumeration previously ran up to 6 x 256 class checks for EACH
// requested component within ONE ImGui frame. On an emulator or slow Android
// device this can make the whole panel unresponsive when Third Person is
// enabled. Enumerate once, incrementally, with both read-count and time caps.
struct ComponentSearch {
    int pid{-1};
    uint64_t base{}, local{};
    bool started{}, complete{};
    std::array<uint64_t, 6> arrays{};
    std::array<uint64_t, 256> items{};
    std::array<uint64_t, 7> found{};
    size_t array_index{}, item_index{}, item_count{};
    bool items_loaded{};
};
ComponentSearch search;

constexpr const char* kNames[] = {"qkn", "chc", "xzl", "hpd", "mex", "hez", "nvn"};

void reset_search() { search = {}; }

bool search_step(uint64_t local) {
    if (search.pid != proc::pid || search.base != proc::lib || search.local != local) {
        reset_search();
        search.pid = proc::pid;
        search.base = proc::lib;
        search.local = local;
    }
    if (search.complete) return true;
    if (!search.started) {
        search.started = true;
        const uint64_t container = rpm<uint64_t>(local + 0x20);
        if (!plausible(container) ||
            !mem_read(container + 0x10, search.arrays.data(), sizeof(search.arrays))) {
            // Some parts are not created until the player/camera is active.
            reset_search();
            return false;
        }
    }
    constexpr unsigned kMaxClassChecksPerFrame = 10;
    constexpr long long kMaxElapsedMs = 3;
    const long long started = diag::now_ms();
    unsigned checked = 0;
    while (search.array_index < search.arrays.size() &&
           checked < kMaxClassChecksPerFrame && diag::now_ms() - started < kMaxElapsedMs) {
        if (!search.items_loaded) {
            const uint64_t array = search.arrays[search.array_index];
            const uint64_t count = plausible(array) ? rpm<uint64_t>(array + 0x18) : 0;
            if (!count || count > search.items.size() ||
                !mem_read(array + 0x20, search.items.data(), count * sizeof(uint64_t))) {
                ++search.array_index;
                continue;
            }
            search.item_count = size_t(count);
            search.item_index = 0;
            search.items_loaded = true;
        }
        if (search.item_index < search.item_count) {
            const uint64_t object = search.items[search.item_index++];
            ++checked;
            if (plausible(object) && !(object & 7)) {
                // Only one class-name lookup per candidate. The previous
                // implementation repeated it for all seven target classes.
                const uint64_t klass = rpm<uint64_t>(object);
                std::string name, ns;
                if (plausible(klass) && !(klass & 7) &&
                    il2cpp::klass_identity(klass, name, ns)) {
                    for (size_t j = 0; j < search.found.size(); ++j)
                        if (!search.found[j] && name == kNames[j]) search.found[j] = object;
                }
            }
        }
        if (search.item_index == search.item_count) {
            search.items_loaded = false;
            search.item_count = search.item_index = 0;
            ++search.array_index;
        }
    }
    search.complete = search.array_index == search.arrays.size();
    return search.complete;
}

bool same_driver() {
    return saved.pid > 0 && saved.pid == proc::pid && saved.base != 0 &&
        saved.base == proc::lib &&
        memv2::engine().validate_identity(saved.driver_guard) &&
        class_named(saved.driver, "kmc") &&
        rpm<uint64_t>(saved.eml + 0x50) == saved.driver &&
        rpm<uint64_t>(saved.driver + 0x20) == saved.camera &&
        rpm<uint64_t>(saved.camera + 0x10) == saved.native &&
        rpm<int>(saved.native + 8) == saved.instance;
}

bool same_owner() {
    return saved.net_id != 0 && same_driver() &&
        memv2::engine().validate_identity(saved.actor_guard) &&
        memv2::engine().validate_identity(saved.driver_guard) &&
        rpm<uint32_t>(saved.local + v100::net_object_id) == saved.net_id &&
        rpm<uint64_t>(saved.eml + 0x18) == saved.local &&
        player::local(saved.local);
}

void remember_mode(uint64_t object, int offset) {
    if (!plausible(object) || saved.modes_count >= saved.modes.size()) return;
    const uint64_t klass = rpm<uint64_t>(object);
    uint8_t initial = 255;
    if (!plausible(klass) || !mem_read(object + uint64_t(offset), &initial, 1) || initial > 1)
        return;
    saved.modes[saved.modes_count++] = {object, klass, offset, initial, false};
}

bool restore_receipt(memv2::WriteReceipt& receipt) {
    if (!receipt.active) return true;
    const auto r = memv2::engine().restore_change(receipt);
    if (r) return true;
    if (r.error == memv2::Error::Mismatch) {
        // Another subsystem may have restored the original independently.
        std::vector<uint8_t> current(receipt.original.size());
        if (memv2::engine().read(receipt.address, current.data(), current.size()) &&
            current == receipt.original) {
            receipt.active = false;
            return true;
        }
    }
    return false;
}

void update_dirty() {
    auto& engine = memv2::engine();
    for (size_t i = 0; i < saved.modes_count; ++i) {
        const Mode& m = saved.modes[i];
        if (m.offset != 0x62 || rpm<uint64_t>(m.object) != m.klass) continue;
        uint8_t before = 255;
        if (!engine.read_value(m.object + 0x61, before) || before == 1) continue;
        const uint8_t one = 1;
        if (!saved.dirty_owned) {
            memv2::WriteReceipt receipt;
            if (engine.apply_change(m.object + 0x61, &before, &one, 1, receipt)) {
                saved.dirty_owned = true;
                saved.dirty_original = before;
                saved.dirty_object = m.object;
                saved.dirty_klass = m.klass;
                saved.dirty_receipt = std::move(receipt);
            }
        } else if (saved.dirty_object == m.object) {
            engine.write_verified(m.object + 0x61, &before, &one, 1);
        }
    }
}

void restore() {
    bool confirmed = true;
    const bool driver_ok = same_driver();
    if (saved.offset_owned) {
        if (driver_ok) confirmed &= restore_receipt(saved.offset_receipt);
        else confirmed = false;
    }
    const bool owner_ok = same_owner();
    for (size_t i = 0; i < saved.modes_count; ++i) {
        Mode& m = saved.modes[i];
        if (!m.owned) continue;
        if (owner_ok && rpm<uint64_t>(m.object) == m.klass)
            confirmed &= restore_receipt(m.receipt);
        else confirmed = false;
    }
    if (saved.dirty_owned) {
        if (owner_ok && rpm<uint64_t>(saved.dirty_object) == saved.dirty_klass)
            confirmed &= restore_receipt(saved.dirty_receipt);
        else confirmed = false;
    }
    if (!confirmed) {
        restoration_warning = true;
        diag::log("THIRDPERSON", "restore=unconfirmed (object changed or value conflict)");
    } else if (saved.offset_owned || saved.dirty_owned) {
        restoration_warning = false;
        diag::log("THIRDPERSON", "restore=confirmed");
    }
    saved = {};
    running = false;
    last_camera_write_ms = 0;
}

bool bind(uint64_t local) {
    if (!search.complete || search.pid != proc::pid || search.base != proc::lib ||
        search.local != local) return false;
    saved = {};
    saved.pid = proc::pid;
    saved.base = proc::lib;
    saved.local = local;
    saved.net_id = rpm<uint32_t>(local + v100::net_object_id);
    saved.eml = search.found[0];
    if (!saved.net_id || !plausible(saved.eml)) return false;
    saved.driver = rpm<uint64_t>(saved.eml + 0x50);
    if (!class_named(saved.driver, "kmc")) return false;
    saved.state = rpm<uint64_t>(saved.driver + 0x10);
    saved.camera = rpm<uint64_t>(saved.driver + 0x20);
    if (!class_named(saved.state, "bor") || !plausible(saved.camera)) return false;
    saved.native = rpm<uint64_t>(saved.camera + 0x10);
    if (!plausible(saved.native)) return false;
    saved.instance = rpm<int>(saved.native + 8);
    auto& engine = memv2::engine();
    if (!engine.capture_identity(local + v100::net_object_id, sizeof(saved.net_id), saved.actor_guard) ||
        !engine.capture_identity(saved.driver, sizeof(uint64_t), saved.driver_guard)) return false;
    if (!saved.instance || !same_owner() ||
        !mem_read(saved.driver + 0x38, &saved.original, sizeof(saved.original)) ||
        !std::isfinite(saved.original.x) || !std::isfinite(saved.original.y) ||
        !std::isfinite(saved.original.z) || Vector3::Magnitude(saved.original) > 2.f)
        return false;

    remember_mode(local, 0x80);
    constexpr int kModeOffsets[6] = {0xb8, 0xb8, 0x62, 0x78, 0xd9, 0xa8};
    for (size_t i = 0; i < 6; ++i) remember_mode(search.found[i + 1], kModeOffsets[i]);
    restoration_warning = false;
    return true;
}
} // namespace

void tick(bool enabled, float distance, float height, float shoulder, uint64_t local) {
    if (!enabled || proc::pid <= 0 || !proc::lib || !plausible(local) ||
        !player::local(local) || player::health(local) <= 0) {
        if (saved.pid > 0) restore();
        message = enabled ? "Waiting for local player" : "Disabled";
        next_bind_ms = 0;
        reset_search();
        return;
    }
    if (!std::isfinite(distance) || !std::isfinite(height) || !std::isfinite(shoulder)) {
        if (saved.pid > 0) restore();
        reset_search();
        message = "Invalid camera settings";
        return;
    }
    if (saved.local != local || !same_owner()) {
        if (saved.pid > 0) restore();
        const long long now = diag::now_ms();
        if (now < next_bind_ms) { message = "Finding camera"; return; }
        if (!search_step(local)) { message = "Finding camera (incremental)"; return; }
        if (!bind(local)) {
            saved = {};
            reset_search();
            next_bind_ms = now + 750; // avoid repeated failed scans every frame
            message = "Camera unavailable; retrying";
            return;
        }
        // The same validated component lookup can be reused while this local
        // actor remains alive; no component search on subsequent frames.
        next_bind_ms = 0;
    }
    if (rpm<uint64_t>(saved.driver + 0x10) != saved.state) {
        restore();
        message = "Camera changed";
        return;
    }
    const Vector3 offset(std::clamp(shoulder, -1.f, 1.f),
                         std::clamp(height, -0.2f, 1.5f),
                         -std::clamp(distance, 1.f, 5.f));
    const long long now_ms = diag::now_ms();
    if (last_camera_write_ms && now_ms - last_camera_write_ms < 33) return;
    last_camera_write_ms = now_ms;
    auto& engine = memv2::engine();
    const uint8_t zero = 0;
    bool modified_mode = false;
    for (size_t i = 0; i < saved.modes_count; ++i) {
        Mode& m = saved.modes[i];
        if (rpm<uint64_t>(m.object) != m.klass) continue;
        uint8_t current = 255;
        if (!engine.read_value(m.object + uint64_t(m.offset), current) || current != 1) continue;
        if (!m.owned) {
            memv2::WriteReceipt receipt;
            if (engine.apply_change(m.object + uint64_t(m.offset), &current, &zero, 1, receipt)) {
                m.owned = true;
                m.receipt = std::move(receipt);
                modified_mode = true;
            }
        } else if (engine.write_verified(m.object + uint64_t(m.offset), &current, &zero, 1)) {
            modified_mode = true;
        }
    }
    if (modified_mode) update_dirty();
    Vector3 current{};
    if (!engine.read_value(saved.driver + 0x38, current)) {
        running = false;
        message = "Camera read unavailable";
        return;
    }
    bool confirmed = false;
    if (!saved.offset_owned) {
        memv2::WriteReceipt receipt;
        if (engine.apply_change(saved.driver + 0x38, &current, &offset, sizeof(offset), receipt)) {
            saved.offset_receipt = std::move(receipt);
            saved.offset_owned = true;
            confirmed = true;
        }
    } else if (std::memcmp(&current, &offset, sizeof(offset)) == 0) {
        confirmed = true;
    } else if (std::memcmp(&current, &saved.written, sizeof(current)) == 0 ||
               std::memcmp(&current, &saved.original, sizeof(current)) == 0) {
        confirmed = bool(engine.write_verified(saved.driver + 0x38, &current, &offset, sizeof(offset)));
    } else {
        // An unknown writer changed the field: don't overwrite it blindly.
        restoration_warning = true;
        message = "Camera value changed externally (write blocked)";
    }
    if (confirmed) {
        saved.written = offset;
        saved.offset_receipt.applied.assign(
            reinterpret_cast<const uint8_t*>(&offset),
            reinterpret_cast<const uint8_t*>(&offset) + sizeof(offset));
        running = true;
        message = "Third person active (V2 verified)";
    } else {
        running = false;
        if (!restoration_warning) message = "Camera write unavailable";
    }
}

void pause() {
    if (saved.pid > 0) restore();
    next_bind_ms = 0;
    reset_search();
    message = restoration_warning ? "Disabled (restore unconfirmed)" : "Disabled";
}
bool active() { return running; }
uint64_t camera() { return running ? saved.native : 0; }
const char* status() { return message; }
} // namespace native_third_person
