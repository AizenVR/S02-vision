#pragma once
#include <cstdint>

// Independent silent-shot runtime. It never changes the camera/aim pivots.
namespace curtis_silent {
void publish(bool game_focused);
void shutdown();
const char* status() noexcept;
std::uint64_t paired_shots() noexcept;
}
