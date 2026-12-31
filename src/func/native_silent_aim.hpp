#pragma once
namespace native_silent_aim {
    // Live target candidates and diagnostic orientation state.
    // A confirmed write does not establish that a shot is redirected.
    void tick();
    void draw_fov_overlay(); // Called every frame after menu render; UI only.

    void pause();
    void shutdown();
    const char* status();
}
