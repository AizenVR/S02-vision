#pragma once
#include "../../../Shared/Math/Source/vectors.hpp"
#include "../../../Shared/Common/Source/skeleton_snapshot.hpp"
// Geometry-only port: AL1 retains its own independently tested memory engine.
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace xuwyx::recovered {


// Reconstructed from native RVA 0x41cfe4; not a guessed projection convention.
bool world_to_screen(const Mat4& matrix, const Vec3& world,
                     const Vec2& display_size, Vec2& screen) noexcept;

struct PlayerBox { float left, top, right, bottom; };
// Geometric fragment recovered from player-overlay native RVA 0x2c35d8.
bool project_player_box(const Mat4& matrix, const Vec3& world_origin,
                        const Vec2& display_size, PlayerBox& box) noexcept;
std::uint32_t bar_percentage(std::uint16_t current, std::uint16_t maximum) noexcept;

struct Segment2 { Vec2 from, to; };
// Geometry from RVAs 0x51e018 / 0x51e4b8 / 0x51e6d8. Global enable flags,
// rendering styles, and game-memory acquisition belong to the caller.
std::size_t project_skeleton(const Mat4& matrix, const SkeletonSnapshot& bones,
                             const Vec2& display_size,
                             std::array<Segment2, 18>& output) noexcept;

// These are RVAs INSIDE THE LOADER executable, never offsets in the game's .so.
namespace native_rva {
constexpr std::uintptr_t world_to_screen = 0x41cfe4;
constexpr std::uintptr_t read_pointer_checked = 0x471bb8;
constexpr std::uintptr_t read_pointer_or_default = 0x471cb8;
constexpr std::uintptr_t read_exact = 0x471d94;
constexpr std::uintptr_t read_batch = 0x471e34;
constexpr std::uintptr_t overlay_frame_dispatch = 0x2c26b4;
constexpr std::uintptr_t grenade_trajectory_projection = 0x2cd558;
constexpr std::uintptr_t player_esp_overlay = 0x2c35d8;
constexpr std::uintptr_t skeleton_lines_renderer = 0x51e018;
constexpr std::uintptr_t skeleton_project_pair = 0x51e4b8;
constexpr std::uintptr_t skeleton_project_bone = 0x51e6d8;
constexpr std::uintptr_t exoskeleton_mesh_projection = 0x51ed3c;
}
}
