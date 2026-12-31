#pragma once
#include <cstdint>
namespace native_peeker {
void tick(std::uint64_t local) noexcept;
void pause() noexcept;
const char* status() noexcept;
}
