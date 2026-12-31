#pragma once
#include <cstdint>
// Experimental, on-device external write path for the Nexura Auto Win concept.
// Verified remote write is NOT proof of a server-authoritative match outcome.
namespace native_autowin {
void tick(bool enabled, uint64_t local_player) noexcept;
void pause() noexcept;
const char* status() noexcept;
}
