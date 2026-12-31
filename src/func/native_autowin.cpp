// The NexuraWare Auto Win donor tries two unrelated writes: a "health"
// entry in a legacy Photon property registry and several legacy round timers.
// Neither legacy object chain is compatible with ALexplt 1.1.0's verified
// player registry. Instead, this module attempts the health operation using
// ALexplt's own live player/stat layout. The donor's round-timer writes are
// deliberately NOT ported: no matching 1.1.0 controller was verified.
// Verified read-back is not proof of multiplayer/server-authoritative effect.
#include "native_autowin.hpp"
#include "autowin_policy.hpp"
#include "visuals.hpp"
#include "../ui/theme/theme.hpp"
#include "../game/game.hpp"
#include "../game/player.hpp"
#include "../other/diag.hpp"
#include "../other/memory.hpp"
#include <unordered_map>
#include <cstring>
#include <cstdint>

namespace native_autowin {
namespace {
struct Session {
    int pid = -1;
    uint64_t base = 0, epoch = 0, local = 0;
    uint32_t local_id = 0;
};
Session session{};
std::unordered_map<uint32_t, long long> last_attempt;
const char* message = "Disabled";
bool enabled_before = false;
long long next_tick = 0;
unsigned long long verified_writes = 0;

void state(const char* next) noexcept {
    if (std::strcmp(message, next) != 0) {
        message = next;
        diag::log("AUTOWIN", "status=%s", next);
    }
}
void discard() noexcept {
    session = Session{};
    last_attempt.clear();
    next_tick = 0;
}
} // namespace

void pause() noexcept {
    if (enabled_before) diag::log("AUTOWIN", "pause writes=%llu (no HP restoration)", verified_writes);
    enabled_before = false;
    discard();
    state("Paused");
}

void tick(bool enabled, uint64_t local) noexcept {
    if (!enabled) {
        if (enabled_before) {
            diag::log("AUTOWIN", "disabled writes=%llu (past match events are not reversible)", verified_writes);
            discard();
        }
        enabled_before = false;
        state("Disabled");
        return;
    }
    enabled_before = true;
    auto& engine = memv2::engine();
    engine.bind(proc::pid, proc::lib);
    if (proc::pid <= 0 || !proc::lib || !local || visuals::gameplay_paused()) {
        discard();
        state("Waiting for active local player");
        return;
    }
    uint32_t local_id = 0;
    if (!engine.read_value(local + v100::net_object_id, local_id) ||
        !local_id || !player::local(local)) {
        discard();
        state("Blocked: unverified local player");
        return;
    }
    const int local_team = player::team(local);
    if (local_team != 1 && local_team != 2) {
        state("Waiting for validated team");
        return;
    }
    const Session current{proc::pid, proc::lib, engine.epoch(), local, local_id};
    if (session.pid != current.pid || session.base != current.base ||
        session.epoch != current.epoch || session.local != current.local ||
        session.local_id != current.local_id) {
        session = current;
        last_attempt.clear();
        next_tick = 0;
        state("Session validated; waiting for live targets");
    }
    const long long now = diag::now_ms();
    if (now < next_tick) return;
    next_tick = now + autowin_policy::kMinIntervalMs;
    bool candidates = false;
    for (const auto& enemy : visuals::enemies()) {
        const long long age = now - enemy.sampled_at_ms;
        if (age < 0 || age > autowin_policy::kFreshnessMs || !enemy.health) continue;
        uint32_t live_id = 0;
        if (!engine.read_value(enemy.object + v100::net_object_id, live_id)) continue;
        const int target_team = player::team(enemy.object);
        if (!autowin_policy::candidate(enemy.object, local, enemy.net_id,
                                       live_id, local_team, target_team, enemy.health, age)) continue;
        candidates = true;
        const auto previous = last_attempt.find(live_id);
        if (previous != last_attempt.end() && now - previous->second < autowin_policy::kRepeatTargetMs)
            continue;
        last_attempt[live_id] = now;
        // player::health_sample validates the stats object's actual IL2CPP
        // class, nonzero maximum HP and the complete local stats layout.
        int checked_hp = 0;
        if (!player::health_sample(enemy.object, checked_hp) ||
            checked_hp <= 0 || checked_hp != enemy.health) {
            state("Blocked: stats layout/health changed");
            break;
        }
        uint64_t stats = 0;
        uint16_t expected = 0;
        if (!engine.read_value(enemy.object + v100::player_stats, stats) || !stats ||
            !engine.read_value(stats + v100::stats_hp, expected) || expected != checked_hp) {
            state("Blocked: stats read mismatch");
            break;
        }
        // Re-read the remote entity identity immediately before writing.
        uint32_t final_id = 0;
        if (!engine.read_value(enemy.object + v100::net_object_id, final_id) ||
            final_id != live_id || engine.epoch() != session.epoch) {
            state("Blocked: identity/session changed");
            break;
        }
        const uint16_t requested = 0;
        const auto result = engine.write_verified(stats + v100::stats_hp,
                                                  &expected, &requested, sizeof(requested));
        if (result) {
            ++verified_writes;
            state("Local HP write verified; server result unknown");
            diag::log("AUTOWIN", "hp_write=verified net_id=%u old=%u new=0 total=%llu server_effect=unverified",
                      live_id, unsigned(expected), verified_writes);
        } else {
            state("Write rejected / values changed");
            diag::log("AUTOWIN", "hp_write=failed net_id=%u reason=%s",
                      live_id, memv2::error_name(result.error));
        }
        // Single target per interval: never run unbounded writes in render.
        break;
    }
    if (!candidates) state("Waiting for validated enemies");
    if (last_attempt.size() > 128) last_attempt.clear();
}
const char* status() noexcept { return message; }
} // namespace native_autowin
