#pragma once
// Aim visibility policy: never equate screen projection or unknown geometry
// with unobstructed line of sight. Prefer live Unity raycast, then a verified
// matching collision mesh if the live provider cannot answer.
#include <cstdint>

namespace aim_visibility_check {
enum class Result : std::uint8_t { Unknown = 0, Visible = 1, Blocked = 2 };

inline Result resolve(Result live, Result geometry) noexcept {
    return live != Result::Unknown ? live : geometry;
}
inline bool allow(Result result) noexcept {
    return result == Result::Visible;
}
} // namespace aim_visibility_check
