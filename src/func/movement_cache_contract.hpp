#pragma once
// ABI shared by the freestanding ARM64 payload and the external adapter.
namespace movement_cache_contract {
inline constexpr unsigned kCapacity = 256;
inline constexpr unsigned kEntryBytes = 48;
inline constexpr unsigned kOffset = 0x4080;
inline constexpr unsigned kBytes = kCapacity * kEntryBytes;
inline constexpr unsigned kPayloadEnd = kOffset + kBytes;
static_assert(kPayloadEnd <= 0x8000, "movement cache exceeds remote allocation");
}
