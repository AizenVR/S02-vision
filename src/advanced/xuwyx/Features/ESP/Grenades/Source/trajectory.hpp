#pragma once
#include "../../Source/core.hpp"
#include <cstdint>
#include <optional>
#include <vector>

namespace xuwyx::recovered {
struct TrajectorySnapshot {
    std::vector<Vec3> points;
    std::vector<std::uint32_t> bounce_indices;
    Vec3 endpoint;
};
struct ProjectedTrajectory {
    std::vector<std::vector<Vec2>> polylines;
    std::vector<Vec2> bounce_markers;
    std::optional<Vec2> endpoint;
};
// Geometry from native RVA 0x2cd558. Collision/physics prediction and drawing
// styles are external. initial_point is the optional interpolated current point.
ProjectedTrajectory project_grenade_trajectory(const Mat4& matrix,
    const TrajectorySnapshot& trajectory, const Vec2& display_size,
    std::size_t first_point, const Vec3* initial_point, bool show_bounces);
}
