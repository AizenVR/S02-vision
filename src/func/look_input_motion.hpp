#pragma once

#include <cmath>
#include <cstdint>

// Passive evidence for a candidate look-input float. A matching value in a
// memory snapshot is not sufficient: require distinct camera frames with
// proportional, same-direction pitch movement before considering a probe.
namespace look_input_motion {

struct Evidence {
    bool initialized = false;
    std::uint64_t last_sample_id = 0;
    float last_camera_pitch = 0.f;
    float last_field_value = 0.f;
    unsigned movements = 0;
    unsigned aligned = 0;
    unsigned inverted = 0;
    unsigned divergent = 0;

    void observe(std::uint64_t sample_id, float camera_pitch,
                 float field_value) noexcept {
        if (!sample_id || !std::isfinite(camera_pitch) ||
            !std::isfinite(field_value) || std::fabs(camera_pitch) > 89.5f ||
            std::fabs(field_value) > 180.f) {
            initialized = false;
            return;
        }
        if (initialized && sample_id <= last_sample_id) return;
        if (initialized) {
            const float camera_delta = camera_pitch - last_camera_pitch;
            const float field_delta = field_value - last_field_value;
            if (std::fabs(camera_delta) >= .8f &&
                std::fabs(camera_delta) <= 25.f) {
                ++movements;
                const float gain = field_delta / camera_delta;
                if (std::isfinite(gain) && gain >= .35f && gain <= 2.5f)
                    ++aligned;
                else if (std::isfinite(gain) && gain <= -.35f && gain >= -2.5f)
                    ++inverted;
                else
                    ++divergent;
            }
        }
        last_sample_id = sample_id;
        last_camera_pitch = camera_pitch;
        last_field_value = field_value;
        initialized = true;
    }

    bool ready() const noexcept {
        return movements >= 2 && divergent == 0 &&
               ((aligned >= 2 && inverted == 0) ||
                (inverted >= 2 && aligned == 0));
    }
};

// A candidate at a particular offset must remain within the bounded object
// sampling window. No legacy Wolsaw pitch offset is assumed.
inline bool valid_field_offset(int offset, int window_size = 0x80) noexcept {
    return offset >= 0x10 && (offset % 4) == 0 &&
           offset + static_cast<int>(sizeof(float)) <= window_size;
}

inline bool matches_yaw(float value, float camera_yaw) noexcept {
    return std::isfinite(value) && std::fabs(value) <= 360.5f &&
           std::isfinite(camera_yaw) &&
           (std::fabs(std::remainder(value - camera_yaw, 360.f)) < 4.f ||
            std::fabs(std::remainder(value + camera_yaw, 360.f)) < 4.f);
}

inline bool matches_pitch(float value, float camera_pitch) noexcept {
    return std::isfinite(value) && std::fabs(value) <= 89.5f &&
           std::isfinite(camera_pitch) &&
           std::fabs(std::fabs(value) - std::fabs(camera_pitch)) < .6f;
}

template <typename Emit>
inline void find_pair(float first, float second, int first_offset,
                      float camera_pitch, float camera_yaw, Emit emit) {
    if (!valid_field_offset(first_offset) ||
        !valid_field_offset(first_offset + 4)) return;
    if (matches_pitch(first, camera_pitch) && matches_yaw(second, camera_yaw))
        emit(first_offset);
    if (matches_pitch(second, camera_pitch) && matches_yaw(first, camera_yaw))
        emit(first_offset + 4);
}

} // namespace look_input_motion
