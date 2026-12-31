#pragma once
#include <cstdint>
#include <cstddef>
namespace invisible_policy {
// The source offset 0x88 is experimental, not validated by the IL2CPP dump.
inline constexpr uint64_t kControllerOnPlayer = 0x88;
inline constexpr uint64_t kSlotOnController = 0x88;
inline constexpr uint8_t kRequestedSlot = 10;
inline bool aligned_pointer(uint64_t p) noexcept {
    return p >= 0x100000000ull && p < 0x0001000000000000ull && !(p & 7ull);
}
inline bool candidate(uint64_t local, uint64_t controller, uint64_t klass,
                      uint32_t net_id, uint8_t observed_slot) noexcept {
    return aligned_pointer(local) && aligned_pointer(controller) &&
           aligned_pointer(klass) && local != controller && net_id != 0 &&
           observed_slot <= 20;
}
inline bool retained(uint64_t epoch, uint64_t live_epoch,
                     int pid, int live_pid, uint64_t base, uint64_t live_base,
                     uint64_t local, uint64_t live_local,
                     uint32_t netid, uint32_t live_netid) noexcept {
    return epoch == live_epoch && pid > 0 && pid == live_pid &&
           base != 0 && base == live_base && local == live_local &&
           netid != 0 && netid == live_netid;
}
} // namespace invisible_policy
