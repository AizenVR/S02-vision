#pragma once
#include <cstdint>
namespace native_anti_aim {
void tick(bool requested, std::uint64_t local) noexcept;
void pause() noexcept;
bool installed() noexcept;
const char* status() noexcept;
}
