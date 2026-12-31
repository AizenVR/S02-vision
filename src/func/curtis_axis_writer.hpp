#pragma once
// Curtis camera-pivot writer. The small camera hierarchy stores its local
// quaternions INLINE, unlike Vision's decoded character skeleton hierarchy.
// Resolve + validate both axes before writing either one.
#include "curtis_inline_rig_core.hpp"
#include "../game/player.hpp"
#include <cstddef>
#include <cstdint>

namespace vision_curtis_axes {
inline bool write_pair(uint64_t managed_pitch, uint64_t managed_yaw,
                       float target_pitch, float target_yaw,
                       float current_yaw, bool& pitch_written,
                       bool& yaw_written, const char** failure = nullptr,
                       uint32_t* stride = nullptr) noexcept {
    pitch_written = yaw_written = false;
    const int pid = proc::pid;
    const uint64_t base = proc::lib;
    const uint64_t epoch = memv2::engine().epoch();
    const auto read = [](uint64_t address, void* dest, size_t length) noexcept {
        return mem_read(address, dest, length);
    };
    const auto write = [](uint64_t address, const void* src, size_t length) noexcept {
        return mem_write(address, src, length);
    };
    const auto session = [&]() noexcept {
        return pid > 0 && base != 0 && proc::pid == pid && proc::lib == base &&
               memv2::engine().epoch() == epoch;
    };
    const auto result = inline_rig::apply(read, write, session,
        managed_pitch, managed_yaw, target_pitch, target_yaw, current_yaw);
    pitch_written = result.pitch_written;
    yaw_written = result.yaw_written;
    if (failure) *failure = inline_rig::failure_name(result.failure);
    if (stride) *stride = result.stride;
    return static_cast<bool>(result);
}
} // namespace vision_curtis_axes
