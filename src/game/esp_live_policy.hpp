#pragma once

// Pure, host-testable predicates for fast ESP snapshots.
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace esp_live_policy {
constexpr long long kSnapshotMaxAgeMs = 220; // Keep live geometry responsive, never fade old actors.
constexpr long long kSnapshotGraceAgeMs = 650; // Worker gap tolerance; never use for aim eligibility.
constexpr long long kPresentationAgeMs = 400; // Render-only continuity; identity checks still required.
constexpr long long kCameraMaxAgeMs = 180;
constexpr long long kCameraReuseAgeMs = 650; // Keep the last validated camera briefly while async reacquisition runs.
constexpr long long kTransformRefreshIntervalMs = 80;
constexpr long long kSyncToleranceMs = 120;
constexpr long long kSpectatorSyncToleranceMs = 260;
constexpr long long kSpectatorSnapshotAgeMs = 650;
constexpr long long kSpectatorCameraAgeMs = 900;
inline bool spectator_frame_usable(long long camera_sample,long long actor_sample,long long now) noexcept {
    return camera_sample>0 && actor_sample>0 && now>=camera_sample && now>=actor_sample &&
           now-camera_sample<=kSpectatorCameraAgeMs && now-actor_sample<=kSpectatorSnapshotAgeMs;
}

inline bool identity_matches(uint32_t expected, uint32_t actual) noexcept {
    return expected != 0 && expected == actual;
}
inline bool fresh(long long sampled, long long now, long long max_age) noexcept {
    return sampled > 0 && now >= sampled && now - sampled <= max_age;
}
inline bool finite_position(float x, float y, float z) noexcept {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
           (x != 0.f || y != 0.f || z != 0.f);
}
inline bool snapshot_drawable(long long sampled, long long now, bool worker_pending) noexcept {
    if (sampled <= 0 || now < sampled) return false;
    const long long max_age = worker_pending ? kSnapshotGraceAgeMs : kSnapshotMaxAgeMs;
    return now - sampled <= max_age;
}
// Render-only tolerance between short independent async reads. Aim and
// visibility continue to use the strict underlying sample validity.
inline bool presentation_drawable(long long sampled, long long now,
                                  bool worker_pending) noexcept {
    return fresh(sampled, now, worker_pending ? kSnapshotGraceAgeMs : kPresentationAgeMs);
}
inline bool camera_drawable(long long sampled, long long now, bool spectator = false) noexcept {
    return fresh(sampled, now, spectator ? kSpectatorCameraAgeMs : kCameraReuseAgeMs);
}
// Keep a validated snapshot during a short async roster gap. This is not a
// substitute for a valid process, identity or camera and never extends the
// retention beyond the existing ESP worker's 650ms grace interval.
inline bool retain_while_roster_empty(bool registry_ready, bool valid_anchor,
                                     bool has_identity_checked_actors,
                                     long long camera_sample, long long actor_sample,
                                     long long now, bool spectator) noexcept {
    return registry_ready && valid_anchor && has_identity_checked_actors &&
           camera_drawable(camera_sample, now, spectator) &&
           snapshot_drawable(actor_sample, now, true);
}
// Accept a short asynchronous camera/actor skew without blanking a frame,
// provided both independent measurements are recent. Never extend the
// existing snapshot lifetime or weaken process/identity validation.
inline bool presentation_pair_recent(long long camera_sample, long long actor_sample,
                                     long long now) noexcept {
    return fresh(camera_sample, now, kCameraMaxAgeMs) &&
           fresh(actor_sample, now, kSnapshotMaxAgeMs);
}
inline bool synchronized_samples(long long a, long long b,
                                 long long tolerance = kSyncToleranceMs) noexcept {
    return a > 0 && b > 0 && std::llabs(a - b) <= tolerance;
}
// Matrix layout matches the game's 16 contiguous floats. Validate all 32
// coefficients, not merely the first projection/view scalar.
template <typename Matrix>
inline bool camera_pair_valid(const Matrix& view, const Matrix& projection) noexcept {
    static_assert(sizeof(Matrix) == 16 * sizeof(float), "Unexpected matrix layout");
    const float* v = reinterpret_cast<const float*>(&view);
    const float* p = reinterpret_cast<const float*>(&projection);
    float view_sum = 0.f, projection_sum = 0.f;
    for (int i = 0; i != 16; ++i) {
        if (!std::isfinite(v[i]) || !std::isfinite(p[i]) ||
            std::fabs(v[i]) > 1000000.f || std::fabs(p[i]) > 1000000.f)
            return false;
        view_sum += std::fabs(v[i]);
        projection_sum += std::fabs(p[i]);
    }
    if (view_sum < .01f || projection_sum < .01f) return false;
    // Camera must have a well-formed affine view and perspective projection.
    return std::fabs(v[3]) < .01f && std::fabs(v[7]) < .01f &&
           std::fabs(v[11]) < .01f && std::fabs(v[15] - 1.f) < .05f &&
           std::fabs(p[0]) > .01f && std::fabs(p[0]) <= 20.f &&
           std::fabs(p[5]) > .01f && std::fabs(p[5]) <= 20.f &&
           std::fabs(p[11]) > .5f && std::fabs(p[15]) < .1f;
}
}
