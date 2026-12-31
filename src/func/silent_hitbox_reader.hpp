#pragma once
// External, READ-ONLY inspection of hitbox metadata. No native calls and no
// unsafe guesses for Collider.bounds or Transform.position. This does not
// deliver an exact shot-impact point. All reads belong to the dedicated worker.
#include "silent_hitbox_policy.hpp"
#include "../game/player.hpp"
#include "../game/game.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace silent_hitbox_reader {
constexpr float kEstimates[5] = {1.67f, 1.46f, 1.25f, 1.00f, .85f};
enum class Reason : unsigned char {
    Ok, InvalidIdentity, MissingModel, MissingArray, ArrayLength,
    InconsistentEntries, RegionAbsent, SessionChanged
};
inline const char* reason_name(Reason reason) noexcept {
    switch (reason) {
        case Reason::Ok: return "ok";
        case Reason::InvalidIdentity: return "identity";
        case Reason::MissingModel: return "model-missing";
        case Reason::MissingArray: return "array-missing";
        case Reason::ArrayLength: return "array-length";
        case Reason::InconsistentEntries: return "entries-inconsistent";
        case Reason::RegionAbsent: return "region-absent";
        case Reason::SessionChanged: return "session-changed";
    }
    return "unknown";
}
struct Result {
    Reason reason{Reason::InvalidIdentity};
    bool confirmed{false};
    int human_bone{-1};
    std::uint64_t collider{};
    std::size_t entries{}, valid_entries{}, unique_regions{};
    // The bounds/center of the native Collider were NOT established.
    bool has_world_center{false};
};
// Each owner candidate is checked structurally; no assumption that an
// obfuscated class named jgi in one dump is bis in another.
inline Result inspect_owner(std::uint64_t owner, int selector, std::uint64_t array_offset) {
    Result out{};
    std::uint64_t array = 0, length = 0;
    auto& memory = memv2::engine();
    if (!obj_ptr(owner) ||
        !memory.read_value(owner + array_offset, array) ||
        !obj_ptr(array)) { out.reason = Reason::MissingArray; return out; }
    if (!memory.read_value(array + v100::array_length, length) ||
        length < 2 || length > silent_hitbox_policy::kMaxEntries) {
        out.reason = Reason::ArrayLength; return out;
    }
    // Batch the managed array pointers into one remote read. Each component
    // header is also read in one operation; this keeps the worker bounded.
    std::vector<std::uint64_t> items(std::size_t(length), 0);
    if (!memory.read(array + v100::array_data, items.data(), items.size() * sizeof(std::uint64_t))) {
        out.reason = Reason::InconsistentEntries;
        return out;
    }
    std::vector<silent_hitbox_policy::Candidate> candidates;
    candidates.reserve(items.size());
    for (std::uint64_t component : items) {
        if (!obj_ptr(component)) continue;
        // Managed UnityEngine.Object header + serialized hitbox/collider fields.
        std::array<std::uint8_t, 0x38> header{};
        if (!memory.read(component, header.data(), header.size())) continue;
        silent_hitbox_policy::Candidate c{};
        c.component = component;
        std::memcpy(&c.component_klass, header.data(), sizeof(c.component_klass));
        std::memcpy(&c.component_native, header.data() + v100::unity_cached_ptr, sizeof(c.component_native));
        std::int32_t body_bone = -1;
        std::memcpy(&body_bone, header.data() + astra::offsets::field::hitbox_collider::kHitBox, sizeof(body_bone));
        std::memcpy(&c.collider, header.data() + astra::offsets::field::hitbox_collider::kCollider, sizeof(c.collider));
        c.bone = body_bone;
        if (obj_ptr(c.collider))
            (void)memory.read_value(c.collider + v100::unity_cached_ptr, c.collider_native);
        candidates.push_back(c);
    }
    const auto selected = silent_hitbox_policy::select(candidates, selector);
    out.entries = std::size_t(length);
    out.valid_entries = selected.valid;
    out.unique_regions = selected.unique_bones;
    if (!selected.coherent) {
        out.reason = Reason::InconsistentEntries;
    } else if (!selected.matched) {
        out.reason = Reason::RegionAbsent;
    } else {
        out.reason = Reason::Ok;
        out.confirmed = true;
        out.human_bone = selected.matched_bone;
        out.collider = selected.collider;
    }
    return out;
}
inline Result sample(std::uint64_t actor, std::uint32_t net_id, int selector) {
    Result out{};
    auto& memory = memv2::engine();
    const int pid = memory.pid();
    const std::uint64_t epoch = memory.epoch();
    std::uint32_t observed = 0;
    if (!obj_ptr(actor) || !net_id || selector < 0 || selector > 4 ||
        !memory.read_value(actor + v100::net_object_id, observed) || observed != net_id)
        return out;
    // Fast path: owner previously verified for this precise actor/session.
    struct OwnerCache {
        int pid{-1}; std::uint64_t epoch{}, actor{}, owner{};
        std::uint32_t net_id{};
        int selector{-1};
        std::uint64_t array_offset{astra::offsets::field::jgi::kHitBoxColliders};
        long long negative_retry_ms{};
        Result last_negative{};
        long long last_used_ms{};
    };
    // Keep several actor-specific owners. The former single cache reset on
    // every enemy switch; rapid FOV changes forced the expensive component
    // enumeration again and again even for unchanged players.
    static thread_local std::array<OwnerCache, 8> caches{};
    const long long now = diag::now_ms();
    OwnerCache* selected_cache = nullptr;
    OwnerCache* oldest_cache = &caches[0];
    for (auto& entry : caches) {
        if (entry.pid == pid && entry.epoch == epoch && entry.actor == actor &&
            entry.net_id == net_id) { selected_cache = &entry; break; }
        if (!entry.actor) oldest_cache = &entry;
        else if (oldest_cache->actor && entry.last_used_ms < oldest_cache->last_used_ms)
            oldest_cache = &entry;
    }
    if (!selected_cache) { *oldest_cache = OwnerCache{}; selected_cache = oldest_cache; }
    auto& cache = *selected_cache;
    // RegionAbsent for Head cannot suppress a subsequent Chest lookup.
    if (cache.selector != selector) {
        cache.negative_retry_ms = 0;
        cache.last_negative = Result{};
    }
    cache.pid = pid; cache.epoch = epoch; cache.actor = actor;
    cache.net_id = net_id; cache.selector = selector;
    cache.last_used_ms = now;
    if (cache.negative_retry_ms > now) return cache.last_negative;
    if (obj_ptr(cache.owner)) {
        out = inspect_owner(cache.owner, selector, cache.array_offset);
        // Recycle the owner on a structural failure. Keeping an obsolete
        // pointer previously prevented rediscovery for the lifetime of the
        // session. RegionAbsent does not invalidate an otherwise good owner.
        if (!out.confirmed && out.reason != Reason::RegionAbsent) cache.owner = 0;
    }
    if (!out.confirmed && !obj_ptr(cache.owner)) {
        // The ARM64 profile has jgi, while the separately supplied dump calls
        // the HitBoxCollider[] owner bis. Prefer the profile's Model TypeInfo,
        // but fall back to a small bounded pass over this actor's own parts.
        const std::uint64_t model_klass = class_at(v100::model_typeinfo);
        const std::uint64_t model = obj_ptr(model_klass) ? player::find_part(actor, model_klass) : 0;
        if (obj_ptr(model)) {
            out = inspect_owner(model, selector, astra::offsets::field::jgi::kHitBoxColliders);
            if (out.confirmed || out.reason == Reason::RegionAbsent) {
                cache.owner = model;
                cache.array_offset = astra::offsets::field::jgi::kHitBoxColliders;
            }
        }
        if (!obj_ptr(cache.owner)) {
            const std::uint64_t container = rpm<std::uint64_t>(actor + v100::player_parts);
            const std::uint64_t list = obj_ptr(container) ? rpm<std::uint64_t>(container + v100::parts_list) : 0;
            const std::uint64_t array = obj_ptr(list) ? rpm<std::uint64_t>(list + v100::list_items) : 0;
            const int count = obj_ptr(list) ? rpm<int>(list + v100::list_count) : 0;
            const std::uint64_t capacity = obj_ptr(array) ? rpm<std::uint64_t>(array + v100::array_length) : 0;
            if (obj_ptr(array) && count > 0 && count <= 64 && capacity >= std::uint64_t(count) && capacity <= 256) {
                // No heap-wide or transform-tree scans. The first 24 components
                // are the maximum examined in one attempt, on the worker only.
                for (int i = 0; i < count && i < 24; ++i) {
                    const std::uint64_t part = rpm<std::uint64_t>(array + v100::array_data + std::uint64_t(i) * 8);
                    if (!obj_ptr(part) || part == model) continue;
                    // bis from dump.cs owns the array at +0x18; sdj has a
                    // second variant at +0x50. Accept either only after the
                    // complete structural checks, never by offset alone.
                    for (const std::uint64_t off : {std::uint64_t(0x18), std::uint64_t(0x50)}) {
                        const Result candidate = inspect_owner(part, selector, off);
                        if (candidate.confirmed || candidate.reason == Reason::RegionAbsent) {
                            cache.owner = part;
                            cache.array_offset = off;
                            out = candidate;
                            break;
                        }
                    }
                    if (obj_ptr(cache.owner)) break;
                }
            }
        }
    }
    if (!out.confirmed) {
        // Avoid repeatedly enumerating every part when a rig is not ready.
        cache.last_negative = out;
        cache.negative_retry_ms = now + 1500;
    } else {
        cache.negative_retry_ms = 0;
    }
    if (memory.pid() != pid || memory.epoch() != epoch ||
        !memory.read_value(actor + v100::net_object_id, observed) || observed != net_id) {
        cache = OwnerCache{};
        out = Result{};
        out.reason = Reason::SessionChanged;
    }
    return out;
}
} // namespace silent_hitbox_reader
