#include "core.hpp"
#include "projection_math.hpp"
#include <array>
#include <cmath>
#include <algorithm>

namespace xuwyx::recovered {

bool world_to_screen(const Mat4& matrix, const Vec3& world,
                     const Vec2& display_size, Vec2& screen) noexcept {
    const float point[]={world.x,world.y,world.z};
    const float display[]={display_size.x,display_size.y};
    float output[]={screen.x,screen.y};
    const bool result=project_world_values(matrix.value,point,display,output);
    screen={output[0],output[1]};
    return result;
}



bool project_player_box(const Mat4& matrix, const Vec3& world_origin,
                        const Vec2& display_size, PlayerBox& box) noexcept {
    Vec2 anchor{}, head{}, feet{};
    const Vec3 mid{world_origin.x, world_origin.y + 1.0f, world_origin.z};
    const Vec3 top{world_origin.x, world_origin.y + 1.7f, world_origin.z};
    if (!world_to_screen(matrix, mid, display_size, anchor)
        || !world_to_screen(matrix, top, display_size, head)
        || !world_to_screen(matrix, world_origin, display_size, feet)) return false;
    const float height = std::abs(head.y - feet.y);
    if (!(height >= 4.0f && height <= display_size.y * 2.0f)) return false;
    const float padding = std::abs(height * 0.25f) + 1.0f;
    PlayerBox projected{std::min(head.x, feet.x) - padding,
                        head.y - 1.0f, std::max(head.x, feet.x) + padding, feet.y + 1.0f};
    if (projected.right < 0.0f || projected.bottom < 0.0f
        || projected.left > display_size.x || projected.top > display_size.y) return false;
    box = projected;
    return true;
}

std::uint32_t bar_percentage(std::uint16_t current, std::uint16_t maximum) noexcept {
    if (maximum == 0) return std::min<std::uint32_t>(current, 100);
    const auto value = static_cast<std::uint32_t>(
        static_cast<float>(current) / static_cast<float>(maximum) * 100.0f + 0.5f);
    return std::min<std::uint32_t>(value, 100);
}

std::size_t project_skeleton(const Mat4& matrix, const SkeletonSnapshot& bones,
                             const Vec2& display_size,
                             std::array<Segment2, 18>& output) noexcept {
    if (!(display_size.x > 1.0f && display_size.y > 1.0f)) return 0;
    constexpr unsigned edges[][2] = {
        {0,1}, {1,5}, {1,9}, {1,4}, {4,3}, {3,13},
        {5,6}, {6,7}, {7,8}, {9,10}, {10,11}, {11,12},
        {14,18}, {14,15}, {15,16}, {18,19}, {19,20}
    };
    std::array<Vec2, 22> projected{};
    std::array<bool, 22> has_projection{};
    auto project = [&](unsigned index) {
        if (!bones.valid[index]) return false;
        const Vec3& p = bones.position[index];
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
        if (!has_projection[index]) {
            if (!world_to_screen(matrix, p, display_size, projected[index])) return false;
            has_projection[index] = true;
        }
        return true;
    };
    std::size_t count = 0;
    for (const auto& edge : edges) {
        if (project(edge[0]) && project(edge[1]))
            output[count++] = {projected[edge[0]], projected[edge[1]]};
    }
    if (project(14) && project(18) && project(13)) {
        const Vec2 midpoint{(projected[14].x + projected[18].x) * 0.5f,
                            (projected[14].y + projected[18].y) * 0.5f};
        output[count++] = {midpoint, projected[13]};
    }
    return count;
}






}
