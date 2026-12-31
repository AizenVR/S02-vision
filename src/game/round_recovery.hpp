#pragma once
#include <cstdint>

// Conservative, process-local round-transition liveness monitor.
// No game-memory access: it only decides when an existing discovery snapshot
// has been empty or has lacked a local player for too long.
namespace round_recovery {
struct Watchdog {
    static constexpr long long kEmptyTimeoutMs = 12000;
    static constexpr long long kBootstrapTimeoutMs = 20000;
    static constexpr long long kNoLocalTimeoutMs = 15000;
    static constexpr long long kRetryIntervalMs = 12000;

    bool had_players = false;
    long long empty_since_ms = 0;
    long long bootstrap_since_ms = 0;
    long long missing_local_since_ms = 0;
    long long last_recovery_ms = 0;

    void reset() { *this = Watchdog{}; }

    bool due(long long now, long long started, long long timeout) const {
        return started > 0 && now >= started && now - started >= timeout &&
               (last_recovery_ms == 0 || now - last_recovery_ms >= kRetryIntervalMs);
    }

    // An initially valid but permanently empty registry never sets had_players.
    // Without a bootstrap check, the old watchdog cannot ever request recovery.
    bool observe_bootstrap(bool registry_bound, bool populated, long long now) {
        if (!registry_bound || populated || had_players) {
            bootstrap_since_ms = 0;
            return false;
        }
        if (!bootstrap_since_ms) bootstrap_since_ms = now;
        if (!due(now, bootstrap_since_ms, kBootstrapTimeoutMs)) return false;
        last_recovery_ms = now;
        bootstrap_since_ms = 0;
        return true;
    }

    bool observe_population(bool populated, long long now) {
        if (populated) {
            had_players = true;
            empty_since_ms = 0;
            return false;
        }
        if (!had_players) return false;  // Normal loading screen at startup.
        if (!empty_since_ms) empty_since_ms = now;
        if (!due(now, empty_since_ms, kEmptyTimeoutMs)) return false;
        last_recovery_ms = now;
        empty_since_ms = now;
        return true;
    }

    bool observe_local(bool local_present, bool has_players, long long now) {
        if (local_present || !has_players || !had_players) {
            missing_local_since_ms = 0;
            return false;
        }
        if (!missing_local_since_ms) missing_local_since_ms = now;
        if (!due(now, missing_local_since_ms, kNoLocalTimeoutMs)) return false;
        last_recovery_ms = now;
        missing_local_since_ms = now;
        return true;
    }
};
// Low-cost epoch monitor: uses already validated player identity and world
// references. An inferred transition is NOT an authoritative round number.
// Require two observations of the new identity to reject transient reads.
struct EpochMonitor {
    enum class Event { None, Bootstrap, Transition, Periodic };
    static constexpr long long kPeriodicMs = 5000;
    uint32_t last_id = 0;
    uint64_t last_world = 0, last_registry = 0;
    uint32_t pending_id = 0;
    uint64_t pending_world = 0, pending_registry = 0;
    unsigned confirmations = 0, generation = 0;
    long long last_check_ms = 0;

    void reset() { *this = EpochMonitor{}; }
    Event observe(uint32_t id, uint64_t world, uint64_t registry, long long now) {
        if (id == 0 || world == 0 || registry == 0) return Event::None;
        if (!last_id) {
            last_id = id; last_world = world; last_registry = registry;
            last_check_ms = now;
            return Event::Bootstrap;
        }
        const bool changed = id != last_id || world != last_world || registry != last_registry;
        if (changed) {
            if (id == pending_id && world == pending_world && registry == pending_registry) {
                if (++confirmations >= 2) {
                    last_id = id; last_world = world; last_registry = registry;
                    pending_id = 0; pending_world = pending_registry = 0;
                    confirmations = 0; ++generation;
                    last_check_ms = now;
                    return Event::Transition;
                }
            } else {
                pending_id = id; pending_world = world;
                pending_registry = registry; confirmations = 1;
            }
        } else {
            pending_id = 0; pending_world = pending_registry = 0;
            confirmations = 0;
        }
        if (now >= last_check_ms && now - last_check_ms >= kPeriodicMs) {
            last_check_ms = now;
            return Event::Periodic;
        }
        return Event::None;
    }
};

}  // namespace round_recovery
