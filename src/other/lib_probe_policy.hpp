#pragma once

#include <cstddef>
#include <cstdint>

namespace lib_probe_policy {
// An Android game can expose thousands of maps before its engine is loaded.
// Avoid probing every mapped region during the first few seconds of startup.
inline constexpr std::int64_t kUnnamedFallbackDelayMs = 5000;

inline bool defer_unnamed_fallback(std::size_t named_segments,
                                   std::int64_t first_unnamed_ms,
                                   std::int64_t now_ms) noexcept {
    return named_segments == 0 && first_unnamed_ms > 0 &&
           now_ms >= first_unnamed_ms &&
           now_ms - first_unnamed_ms < kUnnamedFallbackDelayMs;
}
} // namespace lib_probe_policy
