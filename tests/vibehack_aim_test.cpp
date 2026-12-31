#include "../src/func/vibehack_aim_core.hpp"
#include "../src/func/aim_visibility_priority.hpp"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace {
bool near(float a, float b, float tolerance = 0.15f) {
    return std::fabs(a - b) <= tolerance;
}
}
int main() {
    using namespace vibehack_aim;
    assert(bone_choices.size() == 16);
    assert(bone_id(0) == 10); // head
    assert(bone_id(1) == 9);  // neck
    assert(bone_id(2) == 8);  // chest
    assert(bone_id(3) == 0);  // pelvis
    assert(bone_id(15) == 6); // right foot
    assert(bone_id(13) == 4); // right knee
    assert(bone_id(-1) == -1 && bone_id(16) == -1);

    const Vec3 eye{0.f, 0.f, 0.f}, forward{0.f, 0.f, 1.f};
    Angles angles{};
    assert(target_angles(eye, {0.f, 0.f, 20.f}, angles));
    assert(near(angles.pitch, 0.f) && near(angles.yaw, 0.f));
    assert(target_angles(eye, {20.f, 0.f, 20.f}, angles));
    assert(near(angles.pitch, 0.f) && near(angles.yaw, 45.f));
    assert(target_angles(eye, {-20.f, 0.f, 20.f}, angles));
    assert(near(angles.yaw, -45.f));
    assert(target_angles(eye, {0.f, 10.f, 10.f}, angles));
    assert(near(angles.pitch, -45.f));
    assert(target_angles(eye, {0.f, -10.f, 10.f}, angles));
    assert(near(angles.pitch, 45.f));
    assert(!target_angles(eye, eye, angles));
    assert(!target_angles(eye, {NAN, 0.f, 20.f}, angles));

    const auto full = solve(eye, forward, {20.f, 20.f, 20.f}, 1.f / 60.f, 0.f);
    assert(full.valid);
    assert(near(full.yaw_delta, 45.f) && near(full.pitch_delta, -35.264f));
    const auto smooth = solve(eye, forward, {20.f, 20.f, 20.f}, .016f, 100.f);
    assert(smooth.valid);
    assert(smooth.yaw_delta > 5.f && smooth.yaw_delta < 8.f);
    assert(smooth.pitch_delta < -4.f && smooth.pitch_delta > -7.f);
    assert(near(smooth.yaw, smooth.yaw_delta));
    assert(near(smooth.pitch, smooth.pitch_delta));
    // Signed shortest yaw path must not travel 358 degrees across the wrap.
    const float r = 179.f * kRadians;
    const auto wrapped = solve(eye, {std::sin(r), 0.f, std::cos(r)},
                               {std::sin(-179.f * kRadians), 0.f,
                                std::cos(-179.f * kRadians)}, .016f, 0.f);
    assert(wrapped.valid && near(wrapped.yaw_delta, 2.f) && near(wrapped.yaw, -179.f));
    assert(!solve(eye, forward, {10.f, 0.f, 10.f}, 0.f, 100.f).valid);
    assert(!solve(eye, forward, {10.f, 0.f, 10.f}, .101f, 100.f).valid);
    assert(!solve(eye, forward, {10.f, 0.f, 10.f}, .016f, 501.f).valid);
    assert(!solve(eye, forward, {10.f, 0.f, 10.f}, .016f, -1.f).valid);
    assert(!solve(eye, forward, {NAN, 0.f, 20.f}, .016f, 100.f).valid);

    assert(near(fov_radius_pixels(45.f, 1000.f, 2.f), 1000.f));
    assert(fov_radius_pixels(90.f, 1000.f, 2.f) == 0.f);
    assert(fov_radius_pixels(40.f, 0.f, 2.f) == 0.f);
    float px{};
    assert(screen_error(530.f, 540.f, 1000.f, 1000.f, px));
    assert(near(px, 50.f));
    assert(!screen_error(NAN, 540.f, 1000.f, 1000.f, px));

    TargetMode mode{0, 50.f, 200.f};
    Candidate c1{1, 11, {0.f, 0.f, 20.f}, 5.f, 20.f, 50, true};
    Candidate c2{2, 12, {0.f, 0.f, 30.f}, 10.f, 30.f, 10, true};
    Candidate c3{3, 13, {0.f, 0.f, 15.f}, 20.f, 15.f, 90, true};
    assert(valid(c1, mode));
    assert(!valid(Candidate{}, mode));
    assert(preferable(c1, c2, mode));
    mode.priority = 1;
    assert(preferable(c2, c1, mode));
    mode.priority = 2;
    assert(preferable(c3, c1, mode));
    mode.priority = 0;
    std::vector<Candidate> candidates{c1, c2, c3};
    auto visible = aim_visibility_priority::select(candidates, mode, true,
        [](const Candidate& c) { return c.id != 11; });
    assert(visible.present && visible.target.id == 12);
    assert(visible.rays == 2 && visible.blocked == 1);
    candidates = {c1, c2, c3};
    visible = aim_visibility_priority::select(candidates, mode, true,
        [](const Candidate& c) { return c.id != 11; }, 13);
    assert(visible.present && visible.target.id == 13 && visible.rays == 1);
    candidates = {c1};
    visible = aim_visibility_priority::select(candidates, mode, false,
        [](const Candidate&) { return true; });
    assert(!visible.present && visible.unknown == 1 && visible.rays == 0);

    FrameState frame{};
    assert(can_command(frame, 100, 20, 1, 12, 1));
    frame.last_attempt_ms = 100;
    frame.last_camera = 20;
    frame.last_sample = 1;
    frame.last_command_ms = 100;
    assert(!can_command(frame, 115, 20, 2, 12, 1));
    assert(!can_command(frame, 135, 20, 1, 12, 1));
    assert(!can_command(frame, 135, 20, 2, 200, 1));
    assert(can_command(frame, 135, 20, 2, 12, 1));
    assert(near(elapsed_seconds(frame, 135), .035f, .001f));
    return 0;
}
