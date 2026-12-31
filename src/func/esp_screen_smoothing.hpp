#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Visual-only, tightly bounded subpixel stabilization. Never allow a
// presentation filter to trail the authoritative screen projection.
// No prediction, new remote reads or extrapolation are performed here.
namespace esp_screen_smoothing {
struct Point { float x{}, y{}; };
struct Segment { Point head{}, foot{}; };

class Tracker {
    static constexpr std::size_t kSlots = 32;
    static constexpr long long kPauseResetMs = 180;
    static constexpr float kResponseMs = 18.f;
    static constexpr float kMaxVisualOffsetPx = 1.5f;
    static constexpr float kJumpFraction = .18f;
    struct Slot {
        std::uint64_t object{};
        std::uint32_t net_id{};
        Segment displayed{};
        long long updated_ms{};
        bool occupied{};
    };
    std::array<Slot, kSlots> slots_{};
    std::uint64_t epoch_{}, camera_{}, camera_sample_id_{};
    std::uint32_t round_{};
    float width_{}, height_{};
    long long frame_ms_{};
    bool initialized_{};

    static bool finite(const Segment& p) noexcept {
        return std::isfinite(p.head.x) && std::isfinite(p.head.y) &&
               std::isfinite(p.foot.x) && std::isfinite(p.foot.y);
    }
    static float max_displacement(const Segment& a, const Segment& b) noexcept {
        return std::max(std::hypot(a.head.x - b.head.x, a.head.y - b.head.y),
                        std::hypot(a.foot.x - b.foot.x, a.foot.y - b.foot.y));
    }
    static Point blend(Point from, Point to, float alpha) noexcept {
        return {from.x + alpha * (to.x - from.x),
                from.y + alpha * (to.y - from.y)};
    }
    static Point anchor(Point displayed, Point raw) noexcept {
        const float dx = displayed.x - raw.x;
        const float dy = displayed.y - raw.y;
        const float distance = std::hypot(dx, dy);
        if (!std::isfinite(distance) || distance <= kMaxVisualOffsetPx) return displayed;
        const float fraction = kMaxVisualOffsetPx / distance;
        return {raw.x + dx * fraction, raw.y + dy * fraction};
    }
public:
    void reset() noexcept {
        slots_ = {};
        initialized_ = false;
        frame_ms_ = 0;
    }

    void begin_frame(float width, float height, long long now_ms,
                     std::uint64_t epoch, std::uint64_t camera,
                     std::uint32_t round, std::uint64_t camera_sample_id) noexcept {
        const bool changed = !initialized_ || width != width_ || height != height_ ||
                             epoch != epoch_ || camera != camera_ || round != round_ ||
                             camera_sample_id != camera_sample_id_ ||
                             now_ms < frame_ms_ || now_ms - frame_ms_ > kPauseResetMs;
        if (changed) reset();
        initialized_ = std::isfinite(width) && std::isfinite(height) &&
                       width > 0.f && height > 0.f && now_ms > 0 &&
                       epoch != 0 && camera != 0;
        width_ = width;
        height_ = height;
        epoch_ = epoch;
        camera_ = camera;
        camera_sample_id_ = camera_sample_id;
        round_ = round;
        frame_ms_ = now_ms;
    }

    bool smooth(std::uint64_t object, std::uint32_t net_id,
                const Segment& projection, long long now_ms,
                Segment& out) noexcept {
        if (!finite(projection)) return false;
        out = projection;
        if (!initialized_ || !object || !net_id || now_ms != frame_ms_) return true;
        // Offscreen transitions are instantaneous: smoothing positions far
        // outside the viewport can pull the marker across unrelated geometry.
        const float x_limit = width_ * 2.f, y_limit = height_ * 2.f;
        if (std::fabs(projection.head.x) > x_limit ||
            std::fabs(projection.foot.x) > x_limit ||
            std::fabs(projection.head.y) > y_limit ||
            std::fabs(projection.foot.y) > y_limit) return true;

        Slot* slot = nullptr;
        Slot* empty = nullptr;
        Slot* oldest = &slots_[0];
        for (auto& candidate : slots_) {
            if (candidate.occupied && candidate.object == object &&
                candidate.net_id == net_id) {
                slot = &candidate;
                break;
            }
            if (!candidate.occupied && !empty) empty = &candidate;
            if (candidate.updated_ms < oldest->updated_ms) oldest = &candidate;
        }
        if (!slot) {
            slot = empty ? empty : oldest;
            *slot = {object, net_id, projection, now_ms, true};
            return true;
        }
        const long long dt = now_ms - slot->updated_ms;
        const float max_jump = std::hypot(width_, height_) * kJumpFraction;
        if (dt <= 0 || dt > kPauseResetMs ||
            max_displacement(slot->displayed, projection) > max_jump) {
            slot->displayed = projection;
        } else {
            const float alpha = 1.f - std::exp(-static_cast<float>(dt) / kResponseMs);
            // Keep every drawn anchor within 1.5 px of the latest projection.
            // The old 45-ms unbounded screen-space easing visibly detached
            // boxes from players when the camera or actor moved.
            slot->displayed.head = anchor(blend(slot->displayed.head, projection.head, alpha),
                                          projection.head);
            slot->displayed.foot = anchor(blend(slot->displayed.foot, projection.foot, alpha),
                                          projection.foot);
        }
        slot->updated_ms = now_ms;
        out = slot->displayed;
        return true;
    }
};
}  // namespace esp_screen_smoothing
