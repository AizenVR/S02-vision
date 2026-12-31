#include "trajectory.hpp"
#include <utility>

namespace xuwyx::recovered {
ProjectedTrajectory project_grenade_trajectory(const Mat4& matrix,
    const TrajectorySnapshot& trajectory, const Vec2& display_size,
    std::size_t first_point, const Vec3* initial_point, bool show_bounces) {
    ProjectedTrajectory result;
    if (first_point >= trajectory.points.size()) return result;
    std::vector<Vec2> segment;
    auto flush = [&] {
        if (segment.size() > 1) result.polylines.push_back(std::move(segment));
        segment.clear();
    };
    auto append = [&](const Vec3& world) {
        Vec2 screen{};
        if (world_to_screen(matrix,world,display_size,screen)) segment.push_back(screen);
        else flush();
    };
    if (initial_point) {
        ++first_point;
        append(*initial_point);
    }
    for (std::size_t i = first_point; i < trajectory.points.size(); ++i)
        append(trajectory.points[i]);
    flush();
    if (show_bounces) {
        for (auto index : trajectory.bounce_indices) {
            if (index < first_point || index >= trajectory.points.size()) continue;
            Vec2 screen{};
            if (world_to_screen(matrix,trajectory.points[index],display_size,screen))
                result.bounce_markers.push_back(screen);
        }
    }
    Vec2 screen{};
    if (world_to_screen(matrix,trajectory.endpoint,display_size,screen)) result.endpoint = screen;
    return result;
}
}
