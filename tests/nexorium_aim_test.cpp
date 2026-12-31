#include "../src/func/nexorium_aim_core.hpp"
#include "../src/func/aim_visibility_priority.hpp"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace {
constexpr float kTolerance = 0.12f;
bool near(float a, float b, float tol = kTolerance) {
    return std::fabs(a - b) <= tol;
}
}
int main() {
    using namespace nexorium_aim;
    const Vec3 eye{0.f, 0.f, 0.f}, ahead{0.f, 0.f, 1.f};
    Angles offset{};
    assert(angles_to({0.f, 0.f, 20.f}, eye, ahead, offset));
    assert(near(offset.pitch, 0.f) && near(offset.yaw, 0.f));
    assert(angles_to({20.f, 0.f, 20.f}, eye, ahead, offset));
    assert(near(offset.yaw, 45.f) && near(offset.pitch, 0.f));
    assert(angles_to({-20.f, 0.f, 20.f}, eye, ahead, offset));
    assert(near(offset.yaw, -45.f));
    assert(angles_to({0.f, 10.f, 10.f}, eye, ahead, offset));
    assert(near(offset.pitch, -45.f));
    assert(angles_to({0.f, -10.f, 10.f}, eye, ahead, offset));
    assert(near(offset.pitch, 45.f));
    assert(angles_to({-1.f, 0.f, -10.f}, eye, ahead, offset));
    assert(std::fabs(offset.yaw) > 170.f);

    const auto snap = solve(eye, ahead, {20.f, 20.f, 20.f}, 1.f / 60.f, 0.f);
    assert(snap.valid);
    assert(near(snap.yaw_delta, 18.f) && near(snap.pitch_delta, -18.f));
    assert(near(snap.yaw, 18.f) && near(snap.pitch, -18.f));
    const auto smooth = solve(eye, ahead, {20.f, 20.f, 20.f}, .016f, 100.f);
    assert(smooth.valid);
    assert(smooth.yaw_delta > 0.f && smooth.yaw_delta <= 2.89f);
    assert(smooth.pitch_delta < 0.f && smooth.pitch_delta >= -2.89f);
    assert(near(smooth.yaw, smooth.yaw_delta));
    assert(near(smooth.pitch, smooth.pitch_delta));
    assert(!solve(eye, ahead, {10.f, 0.f, 20.f}, 0.f, 100.f).valid);
    assert(!solve(eye, ahead, {10.f, 0.f, 20.f}, .101f, 100.f).valid);
    assert(!solve(eye, ahead, {10.f, 0.f, 20.f}, .016f, -1.f).valid);
    assert(!solve(eye, ahead, {NAN, 0.f, 20.f}, .016f, 100.f).valid);
    assert(!solve(eye, ahead, {0.f, 10.f, 0.f}, .016f, 100.f).valid);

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
    // The legacy Nexorium math and current VISION visibility selector use
    // distinct candidate contracts. Exercise each with its own exact type.
    vibehack_aim::TargetMode vision_mode{0, 50.f, mode.max_distance};
    vibehack_aim::Candidate v1{1, 11, {0.f, 0.f, 20.f}, 5.f, 20.f, 50, true};
    vibehack_aim::Candidate v2{2, 12, {0.f, 0.f, 30.f}, 10.f, 30.f, 10, true};
    vibehack_aim::Candidate v3{3, 13, {0.f, 0.f, 15.f}, 20.f, 15.f, 90, true};
    std::vector<vibehack_aim::Candidate> candidates{v1, v2, v3};
    auto visible = aim_visibility_priority::select(candidates, vision_mode, true,
        [](const vibehack_aim::Candidate& c) { return c.id != 11; });
    assert(visible.present && visible.target.id == 12);
    assert(visible.rays == 2 && visible.blocked == 1);
    candidates = {v1, v2, v3};
    visible = aim_visibility_priority::select(candidates, vision_mode, true,
        [](const vibehack_aim::Candidate& c) { return c.id != 11; }, 13);
    assert(visible.present && visible.target.id == 13 && visible.rays == 1);
    candidates = {v1};
    visible = aim_visibility_priority::select(candidates, vision_mode, false,
        [](const vibehack_aim::Candidate&) { return true; });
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
