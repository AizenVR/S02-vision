#pragma once
#include <cstdint>
struct Vector3;
namespace combat {
    struct CameraWrite {
        bool wrote{};
        bool readback{};
        bool pivot_a{};
        bool pivot_b{};
        bool pitch_applied{};
    };
    CameraWrite write_camera_orientation(std::uint64_t local, float yaw, float pitch);
    struct InputContext {
        bool game_foreground{};
        float screen_width{};
        float screen_height{};
        int display_rotation{-1};
    };
    void set_input_context(InputContext context) noexcept;
    void stop_input() noexcept;
    bool prepare_visibility(std::uint64_t local);
    bool line_of_sight(std::uint64_t local, const Vector3& eye, const Vector3& target);
    void tick();
    const char* work_stage_name();
    const char* status_label();
    const char* temporal_status_label();
}
