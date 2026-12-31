#include "../src/func/wolsaw_aim_core.hpp"
#include "../src/func/aim_axis_limiter.hpp"
#include "../src/func/aim_screen_control.hpp"
#include <cassert>
#include <cmath>
#include <limits>

static bool near(float a, float b, float tolerance = .03f) {
    return std::fabs(a - b) <= tolerance;
}

int main() {
    using namespace wolsaw_aim;
    const Vec3 eye{0.f, 0.f, 0.f};
    const Vec3 forward{0.f, 0.f, 1.f};
    auto right = solve(eye, forward, {10.f, 0.f, 10.f}, 2.f);
    assert(right.valid && near(right.current_yaw, 0.f));
    assert(near(right.requested_yaw, 45.f));
    auto step = aim_axis_limiter::calculate(right, 10.f, 0.f);
    assert(step.valid && near(step.yaw, 10.f));
    assert(near(step.pitch, 0.f) && near(step.fraction, 10.f/45.f));
    assert(aim_axis_limiter::apply(right, step));
    assert(near(right.yaw, 10.f));
    assert(right.horizontal.y > 0.f && near(right.horizontal.x, 0.f));

    const auto left = solve(eye, forward, {-10.f, 0.f, 10.f}, 1.f);
    const auto left_step = aim_axis_limiter::calculate(left, 90.f, 0.f);
    assert(left_step.valid && left_step.yaw < -40.f);

    const auto up = solve(eye, forward, {0.f, 10.f, 10.f}, 1.f);
    const auto up_step = aim_axis_limiter::calculate(up, 90.f, 0.f);
    assert(up_step.valid && near(up_step.yaw, 0.f) && up_step.pitch < -40.f);

    const auto diagonal = solve(eye, forward, {10.f, 10.f, 10.f}, 1.f);
    auto diag_step = aim_axis_limiter::calculate(diagonal, 10.f, 0.f);
    assert(diag_step.valid && diag_step.yaw > 0.f && diag_step.pitch < 0.f);
    assert(std::hypot(diag_step.yaw, diag_step.pitch) <= 10.01f);

    auto close = solve(eye, forward, {.01f, .01f, 10.f}, 2.f);
    assert(!aim_axis_limiter::calculate(close, 30.f, 2.f).valid);
    assert(!aim_axis_limiter::calculate(close, NAN, 0.f).valid);
    assert(!aim_axis_limiter::calculate({}, 30.f, 0.f).valid);

    using aim_screen_control::plan;
    const auto horizontal = plan(1920.f, 1080.f, {1440.f,540.f,true},1.f);
    assert(horizontal.valid && horizontal.x2 > horizontal.x1 && horizontal.y2 == horizontal.y1);
    const auto vertical = plan(1920.f, 1080.f, {960.f,280.f,true},1.f);
    assert(vertical.valid && vertical.x2 == vertical.x1 && vertical.y2 < vertical.y1);
    const auto both = plan(1920.f, 1080.f, {600.f,800.f,true},1.f);
    assert(both.valid && both.x2 < both.x1 && both.y2 > both.y1);
    assert(std::abs(both.x2 - both.x1) <= aim_touch_plan::kMaxSwipePx + 1);
    assert(!plan(1920.f, 1080.f, {2200.f, 800.f, true}, 1.f).valid);
    assert(!plan(1920.f, 1080.f, {1000.f, 540.f, false}, 1.f).valid);
    assert(!plan(1920.f, 1080.f, {1000.f, 540.f, true}, NAN).valid);
    assert(!plan(1920.f, 1080.f, {960.f, 540.f, true}, 1.f).valid);
    return 0;
}
