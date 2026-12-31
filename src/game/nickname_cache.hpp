#pragma once
#include <cstdint>
#include <string>
#include <utility>

// A read failure must not erase a previously confirmed name for the same
// network identity. A different nonempty string is staged until it has been
// observed consistently twice, preventing single-sample mislabels.
namespace nickname_cache {
struct Entry {
    uint32_t id = 0;
    std::string name;
    std::string pending;
    unsigned confirmations = 0;
    long long pending_since_ms = 0;
    long long refreshed = 0;
    long long confirmed_at = 0;
};
inline void observe(Entry& entry, uint32_t id, const std::string& candidate,
                    long long now_ms, bool verified_source = false) {
    if (!id) return;
    if (entry.id != id) {
        entry = Entry{};
        entry.id = id;
    }
    entry.refreshed = now_ms;
    if (candidate.empty()) return;
    // Verified actor-linked profile/props source is already identity-checked.
    // Promote its FIRST known name without requiring a second frame/lookup.
    // Replacements still need two independent observations to guard slot reuse.
    if (verified_source && entry.name.empty() && entry.pending.empty()) {
        entry.name = candidate;
        entry.confirmed_at = now_ms;
        entry.pending.clear();
        entry.confirmations = 0;
        entry.pending_since_ms = 0;
        return;
    }
    if (entry.name == candidate) {
        if (verified_source) entry.confirmed_at = now_ms;
        entry.pending.clear();
        entry.confirmations = 0;
        entry.pending_since_ms = 0;
        return;
    }
    // A verified identity change must never leave the OLD label visible during
    // the two-observation replacement window. The new label is staged first.
    if (verified_source && !entry.name.empty() && entry.name != candidate) {
        entry.name.clear();
        entry.confirmed_at = 0;
    }
    if (entry.pending != candidate || now_ms < entry.pending_since_ms ||
        now_ms - entry.pending_since_ms > 15000) {
        entry.pending = candidate;
        entry.pending_since_ms = now_ms;
        entry.confirmations = 1;
        return;
    }
    if (++entry.confirmations >= 2) {
        entry.name = candidate;
        if (verified_source) entry.confirmed_at = now_ms;
        entry.pending.clear();
        entry.pending_since_ms = 0;
        entry.confirmations = 0;
    }
}
// Refuse to draw a name whose source has not been confirmed recently.
inline bool fresh(const Entry& entry, uint32_t net_id, long long now_ms,
                  long long max_age_ms = 45000) {
    return entry.id == net_id && !entry.name.empty() &&
           entry.confirmed_at > 0 && now_ms >= entry.confirmed_at &&
           now_ms - entry.confirmed_at <= max_age_ms;
}
}
