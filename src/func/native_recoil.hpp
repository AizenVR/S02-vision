#pragma once
#include <cstdint>
namespace native_recoil {
void tick(uint64_t local_player) noexcept;
void pause() noexcept;
const char* status() noexcept;
const char* recoil_status() noexcept;
}
