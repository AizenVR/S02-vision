#pragma once
#include "../../Math/Source/vectors.hpp"
#include <array>

namespace xuwyx::recovered {
// Shared local input for ESP projection and aim bone selection.
struct SkeletonSnapshot {
    std::array<Vec3, 22> position{};
    std::array<bool, 22> valid{};
};
}
