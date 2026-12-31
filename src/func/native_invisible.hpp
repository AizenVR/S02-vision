#pragma once
#include <cstdint>
namespace native_invisible {
// Experimental port of NexuraWare's weapon-slot operation. Not proven in game.
void tick(bool enabled, uint64_t local_player) noexcept;
void pause() noexcept;
const char* status() noexcept;
}
