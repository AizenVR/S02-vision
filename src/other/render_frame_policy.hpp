#pragma once

#include <algorithm>
#include <cmath>

// Render-only pacing policy. No remote memory access, scanner calls, or timers.
// Tracks sustained GPU pressure to simplify optional effects instead of
// creating uneven 45 Hz frame submission.
namespace render_frame_policy {
class Controller {
    double submit_ema_ms_ = 0.0;
    unsigned hot_frames_ = 0;
    unsigned cool_frames_ = 0;
    bool reduced_ = false;
    unsigned hidden_cycle_ = 0;
    unsigned occluded_cycle_ = 0;

public:
    static constexpr int kNormalFrameUs = 16667; // 60 Hz frame budget
    static constexpr int kActiveTargetHz = 60;  // Active overlay: even frame pacing
    static constexpr int kHiddenTargetHz = 20;   // only the minimized menu handle is visible
    static constexpr int kOccludedTargetHz = 5;  // another app or SystemUI has focus
    static constexpr int kIdleFrameUs = 50000;   // no active gameplay camera
    static constexpr double kHeavySubmitMs = 8.5;
    static constexpr double kCoolSubmitMs = 5.5;

    void observe(double submit_ms, bool eligible) {
        // Keep the menu responsive, and never throttle on startup, death, or
        // unknown/non-finite samples. A new active scene gets a fresh budget.
        if (!eligible || !std::isfinite(submit_ms) || submit_ms < 0.0 || submit_ms > 1000.0) {
            submit_ema_ms_ = 0.0;
            hot_frames_ = cool_frames_ = 0;
            reduced_ = false;
            return;
        }
        if (submit_ema_ms_ == 0.0) submit_ema_ms_ = submit_ms;
        else submit_ema_ms_ = 0.92 * submit_ema_ms_ + 0.08 * submit_ms;

        if (!reduced_) {
            hot_frames_ = submit_ema_ms_ > kHeavySubmitMs ? hot_frames_ + 1 : 0;
            if (hot_frames_ >= 24) {
                reduced_ = true;
                hot_frames_ = 0;
                cool_frames_ = 0;
            }
        } else {
            cool_frames_ = submit_ema_ms_ < kCoolSubmitMs ? cool_frames_ + 1 : 0;
            if (cool_frames_ >= 150) {
                reduced_ = false;
                hot_frames_ = 0;
                cool_frames_ = 0;
            }
        }
    }

    // A full-screen chat/settings panel may stall EGL swap even when drawing
    // ImGui geometry is cheap. Use both observed stages for effect budgeting.
    // This never changes the cadence of active ESP frames.
    void observe_compositor(double submit_ms, double swap_ms, bool eligible) {
        if (!std::isfinite(swap_ms) || swap_ms < 0.0)
            observe(submit_ms, eligible);
        else if (!std::isfinite(submit_ms) || submit_ms < 0.0)
            observe(swap_ms, eligible);
        else observe(std::max(submit_ms, swap_ms), eligible);
    }

    bool reduced() const { return reduced_; }
    // Preserve a uniform full-rate overlay while gameplay visuals are active.
    // Skipping 1 in 4 frames produces uneven 16/32 ms spacing and judder.
    // A heavy render sample instead reduces optional draw effects.
    bool submit_frame(bool menu_open, bool live_visuals = true, bool occluded = false) {
        if (occluded) {
            hidden_cycle_ = 0;
            return (occluded_cycle_++ % (60 / kOccludedTargetHz)) == 0;
        }
        occluded_cycle_ = 0;
        if (!menu_open && !live_visuals) {
            return (hidden_cycle_++ % (60 / kHiddenTargetHz)) == 0;
        }
        hidden_cycle_ = 0;
        return true;
    }
    int interval_us(bool low_power_idle) const {
        return low_power_idle ? kIdleFrameUs : kNormalFrameUs;
    }
    int gpu_target_hz(bool menu_open, bool live_visuals = true, bool occluded = false) const {
        if (occluded) return kOccludedTargetHz;
        if (!menu_open && !live_visuals) return kHiddenTargetHz;
        return kActiveTargetHz;
    }
    double average_submit_ms() const { return submit_ema_ms_; }
};
} // namespace render_frame_policy
