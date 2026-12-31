#pragma once
#include <cstdint>
#include <unordered_map>

// Prevent the same managed String instance from being assigned to different
// network actors by a generic component-field scan. This is a conservative
// guard: it does not claim that the first claimant is identity-verified.
namespace nickname_reference_guard {
class Registry {
    int pid_ = -1;
    uint64_t lib_ = 0;
    uint64_t world_ = 0;
    std::unordered_map<uint64_t, unsigned> owners_;
public:
    bool bind(int pid, uint64_t lib, uint64_t world = 0) {
        const bool epoch_change = pid != pid_ || lib != lib_ ||
            (world && world_ && world != world_);
        if (epoch_change) owners_.clear();
        pid_ = pid;
        lib_ = lib;
        if (world) world_ = world;
        if (epoch_change && !world) world_ = 0;
        return epoch_change;
    }
    bool claim(uint64_t ref, unsigned actor) {
        if (!ref || actor < 1 || actor > 64) return false;
        const auto it = owners_.find(ref);
        if (it != owners_.end()) return it->second == actor;
        if (owners_.size() >= 1024) return false; // fail closed
        owners_[ref] = actor;
        return true;
    }
    unsigned owner(uint64_t ref) const {
        const auto it = owners_.find(ref);
        return it == owners_.end() ? 0 : it->second;
    }
};
inline Registry claims;
} // namespace nickname_reference_guard
