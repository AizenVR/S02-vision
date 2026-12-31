#pragma once
#include <cstdint>

namespace native_movement {
struct PeekCommand { bool active=false; float world_x=0.f, world_z=0.f; };
void set_peek(PeekCommand input) noexcept;
void tick(std::uint64_t local) noexcept;
void pause() noexcept;
void shutdown() noexcept;
const char* status() noexcept;
}
