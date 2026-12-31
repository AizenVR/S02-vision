#pragma once
#include <array>
#include <cstdint>
#include <string>

// Names belong to participants (upper byte of NetObjectId), not to short-lived
// objects created on each spawn. Cache is restricted to one process/map epoch.
namespace nickname_session_cache {
constexpr unsigned kMaxActor = 64;
constexpr long long kAbsentResetMs = 120000; // actor slot disappeared for 2 minutes
constexpr long long kRefreshMs = 15000; // gentle background confirmation

inline unsigned actor_of(uint32_t net_id) {
    const unsigned actor = net_id >> 24;
    return actor >= 1 && actor <= kMaxActor ? actor : 0;
}
struct Identity {
    std::string name;
    std::string pending;
    unsigned pending_hits = 0;
    long long pending_at = 0;
    long long last_present = 0;
    long long last_probe = 0;
    long long confirmed_at = 0;
};
class Session {
    std::array<Identity, kMaxActor + 1> names_{};
    int pid_ = -1;
    uint64_t lib_ = 0;
    uint64_t world_ = 0;
    void clear_names() {
        for (auto& entry : names_) entry = Identity{};
    }
public:
    bool bind(int pid, uint64_t lib) {
        if (pid_ == pid && lib_ == lib) return false;
        clear_names(); world_ = 0; pid_ = pid; lib_ = lib;
        return true;
    }
    // A new world instance is a real match/map boundary. Respawns do not
    // change the world pointer and MUST NOT clear participant names.
    bool bind_world(uint64_t world) {
        if (!world) return false;
        if (world_ == world) return false;
        const bool changed = world_ != 0;
        if (changed) clear_names();
        world_ = world;
        return changed;
    }
    void seen(uint32_t net_id, long long now) {
        const unsigned a = actor_of(net_id);
        if (!a) return;
        Identity& entry = names_[a];
        if (entry.last_present && (now < entry.last_present ||
            now - entry.last_present > kAbsentResetMs)) entry = Identity{};
        entry.last_present = now;
    }
    // A repeated label on two participant slots is ambiguous. This can occur
    // after actor reuse or when a stale managed string is borrowed from another
    // player. Do not guess which actor owns the text.
    bool ambiguous(uint32_t net_id, const std::string& value, long long now,
                   long long max_age_ms = 45000) const {
        const unsigned actor = actor_of(net_id);
        if (!actor || value.empty()) return true;
        for (unsigned other = 1; other <= kMaxActor; ++other) {
            if (other == actor) continue;
            const Identity& e = names_[other];
            if (e.name == value && e.confirmed_at > 0 && now >= e.confirmed_at &&
                now - e.confirmed_at <= max_age_ms) return true;
        }
        return false;
    }
    // The old actor name may outlive its owner when a slot is reused.
    // The visual path must use a recently corroborated name, not an unlimited cache.
    const std::string& name_fresh(uint32_t net_id, long long now,
                                  long long max_age_ms = 45000) const {
        static const std::string empty;
        const unsigned a = actor_of(net_id);
        if (!a) return empty;
        const Identity& e = names_[a];
        return e.confirmed_at > 0 && now >= e.confirmed_at &&
            now - e.confirmed_at <= max_age_ms &&
            !ambiguous(net_id, e.name, now, max_age_ms) ? e.name : empty;
    }
    const std::string& name(uint32_t net_id) const {
        static const std::string empty;
        const unsigned a = actor_of(net_id);
        return a ? names_[a].name : empty;
    }
    // If the same nickname was copied to another actor via an ambiguous
    // source, invalidate that actor only. Do not destroy other participants.
    void forget_name(uint32_t net_id) {
        const unsigned a = actor_of(net_id);
        if (!a) return;
        Identity& e = names_[a];
        e.name.clear();
        e.pending.clear();
        e.pending_hits = 0;
        e.pending_at = 0;
        e.confirmed_at = 0;
    }
    // Reject stale labels immediately if an actor-linked source contradicts them.
    void challenge(uint32_t net_id, const std::string& observed) {
        const unsigned a = actor_of(net_id);
        if (!a || observed.empty()) return;
        Identity& e = names_[a];
        if (!e.name.empty() && e.name != observed) {
            e.name.clear();
            e.pending.clear();
            e.pending_hits = 0;
            e.pending_at = 0;
            e.confirmed_at = 0;
        }
    }
    long long last_probe(uint32_t net_id) const {
        const unsigned a = actor_of(net_id);
        return a ? names_[a].last_probe : 0;
    }
    void probed(uint32_t net_id, long long now) {
        const unsigned a = actor_of(net_id);
        if (a) names_[a].last_probe = now;
    }
    void confirmed(uint32_t net_id, const std::string& candidate, long long now) {
        const unsigned a = actor_of(net_id);
        if (!a || candidate.empty()) return; // caller must verify source + quality
        Identity& entry = names_[a];
        if (entry.name.empty()) {
            entry.name = candidate;
            entry.confirmed_at = now;
            entry.pending.clear(); entry.pending_hits = 0;
            return;
        }
        if (entry.name == candidate) {
            entry.confirmed_at = now;
            entry.pending.clear(); entry.pending_hits = 0;
            return;
        }
        // An actor slot can be reused; update only after a second separately
        // confirmed reading, avoiding a one-off source mismatch.
        if (entry.pending != candidate || now <= entry.pending_at ||
            now - entry.pending_at > 60000) {
            entry.pending = candidate; entry.pending_hits = 1; entry.pending_at = now;
            return;
        }
        if (++entry.pending_hits >= 2) {
            entry.name = candidate;
            entry.confirmed_at = now;
            entry.pending.clear(); entry.pending_hits = 0;
        }
    }
};
} // namespace nickname_session_cache
