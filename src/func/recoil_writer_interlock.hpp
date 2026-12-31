#pragma once
// Cross-thread ownership of a weapon's recoil state. Only one module may
// own live write receipts in a process epoch. This is a coordination gate,
// not proof that a particular game effect is active.
#include <atomic>
#include <cstdint>
#include <mutex>

namespace recoil_writer_interlock {
enum class Owner : uint8_t { None, NoRecoil };
class Gate {
    mutable std::mutex mutex_;
    std::atomic<Owner> requested_{Owner::None};
    Owner owner_ = Owner::None;
    uint64_t epoch_ = 0;
    uint64_t weapon_ = 0;
public:
    void request(Owner mode) noexcept { requested_.store(mode, std::memory_order_release); }
    Owner requested() const noexcept { return requested_.load(std::memory_order_acquire); }
    bool permitted(Owner who) const noexcept { return requested() == who; }
    bool acquire(Owner who, uint64_t epoch, uint64_t weapon) {
        if (who == Owner::None || !epoch || !weapon || !permitted(who)) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if (!permitted(who)) return false;
        // A new process incarnation cannot inherit an old writer's lease.
        if (owner_ != Owner::None && epoch_ != epoch) {
            owner_ = Owner::None; epoch_ = 0; weapon_ = 0;
        }
        if (owner_ == Owner::None) {
            owner_ = who; epoch_ = epoch; weapon_ = weapon;
            return true;
        }
        return owner_ == who && epoch_ == epoch && weapon_ == weapon;
    }
    void release(Owner who, uint64_t epoch, uint64_t weapon) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (owner_ == who && epoch_ == epoch && weapon_ == weapon) {
            owner_ = Owner::None; epoch_ = 0; weapon_ = 0;
        }
    }
    Owner current_owner(uint64_t epoch) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return owner_ != Owner::None && epoch == epoch_ ? owner_ : Owner::None;
    }
};
inline Gate& instance() { static Gate value; return value; }
}
