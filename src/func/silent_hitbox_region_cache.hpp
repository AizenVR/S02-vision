#pragma once
// Render-thread-only cache of *region identity*, never collider world geometry.
// Network identity, process generation and source age must all match.
#include "silent_hitbox_policy.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace silent_hitbox_region_cache {
inline constexpr long long kMaxRegionAgeMs = 900;
struct Entry {
    int pid{-1};
    std::uint64_t epoch{}, generation{}, object{};
    std::uint32_t net_id{};
    int bone{}, human_bone{-1};
    std::uint64_t collider{};
    bool valid{false};
    long long measured_ms{};
};
class Cache {
    std::array<Entry,8> entries_{};
public:
    void clear() noexcept { entries_ = {}; }
    void remember(const Entry& reply) noexcept {
        if (!reply.valid) return;
        std::size_t slot = entries_.size(), oldest_slot = 0;
        long long oldest_ms = 0x7fffffffffffffffLL;
        for (std::size_t i=0; i<entries_.size(); ++i) {
            const Entry& current=entries_[i];
            if (current.valid && current.pid==reply.pid &&
                current.epoch==reply.epoch && current.generation==reply.generation &&
                current.object==reply.object && current.net_id==reply.net_id &&
                current.bone==reply.bone) { slot=i; break; }
            if (!current.valid) { slot=i; break; }
            if (current.measured_ms<oldest_ms) {
                oldest_ms=current.measured_ms;
                oldest_slot=i;
            }
        }
        if (slot==entries_.size()) slot=oldest_slot;
        entries_[slot]=reply;
    }
    const Entry* find(int pid, std::uint64_t epoch, std::uint64_t generation,
        std::uint64_t object, std::uint32_t net_id, int bone,
        long long now) const noexcept {
        for (const Entry& e : entries_) {
            if (e.valid && e.pid==pid && e.epoch==epoch &&
                e.generation==generation && e.object==object &&
                e.net_id==net_id && e.bone==bone &&
                e.measured_ms>0 && e.measured_ms<=now &&
                now-e.measured_ms<=kMaxRegionAgeMs &&
                silent_hitbox_policy::matching_region(bone, e.human_bone) &&
                silent_hitbox_policy::plausible_address(e.collider)) return &e;
        }
        return nullptr;
    }
};
} // namespace silent_hitbox_region_cache
