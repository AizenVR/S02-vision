#pragma once
#include "../game/local_command_snapshot.hpp"
#include <cstdint>

// A transient read race must not turn off a *verified* installed serializer
// hook on every frame. Never manufacture a token or extend its deadline.
namespace anti_aim_command_grace {
inline constexpr long long kHoldMs = 120;

inline bool transient(local_command_snapshot::Status status) noexcept {
    using S = local_command_snapshot::Status;
    switch (status) {
        case S::OwnerUnreadable:
        case S::WorldUnreadable:
        case S::StoreUnreadable:
        case S::CommandUnreadable:
        case S::TokenUnreadable:
        case S::WorldChanged:
        case S::CommandChanged:
        case S::OwnerChanged:
        case S::StoreChanged:
        case S::TokenChanged:
            return true;
        default:
            return false;
    }
}

struct Gate {
    int pid{-1};
    uint64_t base{}, local{};
    long long last_valid_ms{-1};
    void reset() noexcept { *this = {}; }
    void confirmed(int new_pid, uint64_t new_base, uint64_t new_local,
                   long long now) noexcept {
        if (new_pid <= 0 || !new_base || !new_local || now < 0) {
            reset();
            return;
        }
        pid = new_pid;
        base = new_base;
        local = new_local;
        last_valid_ms = now;
    }
    bool hold(local_command_snapshot::Status reason, int observed_pid,
              uint64_t observed_base, uint64_t observed_local,
              long long now) const noexcept {
        return transient(reason) && pid > 0 && pid == observed_pid &&
               base != 0 && base == observed_base &&
               local != 0 && local == observed_local &&
               last_valid_ms >= 0 && now >= last_valid_ms &&
               now - last_valid_ms <= kHoldMs;
    }
};
}  // namespace anti_aim_command_grace
