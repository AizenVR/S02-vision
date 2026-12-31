#include "../src/other/render_frame_policy.hpp"
#include <cassert>

int main() {
    render_frame_policy::Controller controller;
    assert(controller.interval_us(false) == 16667);
    assert(controller.interval_us(true) == 50000);
    assert(controller.gpu_target_hz(true, true) == 60);
    assert(controller.gpu_target_hz(false, false) == 20);
    assert(controller.gpu_target_hz(true, true, true) == 5);
    for (int i = 0; i < 24; ++i) controller.observe_compositor(11.0, 6.0, true);
    assert(controller.reduced());
    for (int i = 0; i < 300; ++i) controller.observe_compositor(2.0, 2.0, true);
    assert(!controller.reduced());
    for (int i = 0; i < 80; ++i) controller.observe(10.0, true);
    assert(controller.reduced());
    controller.observe(10.0, false);
    assert(!controller.reduced());
    assert(controller.submit_frame(false, true));
    assert(controller.submit_frame(true, true));
    assert(controller.submit_frame(false, false));
    assert(!controller.submit_frame(false, false));
    return 0;
}
