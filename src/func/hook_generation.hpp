#pragma once

namespace hook_generation {
inline constexpr unsigned kModeMask = 0xFFu;
inline constexpr unsigned kGenerationMask = 0x00FFFFFFu;

inline constexpr bool token_restarted(unsigned previous, unsigned current) noexcept {
    // Signed modular ordering allows normal uint32 token wraparound.
    return static_cast<int>(current - previous) < 0;
}
inline constexpr unsigned advance(unsigned current) noexcept {
    const unsigned next = (current + 1u) & kGenerationMask;
    return next ? next : 1u;
}
inline constexpr unsigned pack_mode(unsigned mode, unsigned generation) noexcept {
    return (mode & kModeMask) | ((generation & kGenerationMask) << 8);
}
inline constexpr unsigned unpack_mode(unsigned packed) noexcept {
    return packed & kModeMask;
}
}
