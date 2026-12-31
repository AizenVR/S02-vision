#pragma once

#include <cstddef>
#include "../game/player.hpp"

// AL adapter for the camera yaw-pivot and full weapon-ray writes. The transform
// hierarchy layout is a per-thread, per-memory-epoch cache; ESP's cache cannot
// be assumed to exist in combat's thread. Never write a guessed transform.
namespace aim_transform_writer {

enum class VerificationFailure {
    None,
    InvalidInput,
    TransformWriteRejected,
    PoseDecodeRejected,
    InvalidQuaternion,
    WorldRotationMismatch
};

inline const char* failure_name(VerificationFailure reason) noexcept {
    switch (reason) {
        case VerificationFailure::None: return "none";
        case VerificationFailure::InvalidInput: return "invalid_input";
        case VerificationFailure::TransformWriteRejected: return "transform_write_rejected";
        case VerificationFailure::PoseDecodeRejected: return "pose_decode_rejected";
        case VerificationFailure::InvalidQuaternion: return "invalid_quaternion";
        case VerificationFailure::WorldRotationMismatch: return "world_rotation_mismatch";
    }
    return "unknown";
}

inline bool write_world_rotation(uint64_t native, const Vector4& desired) noexcept {
    if (!obj_ptr(native)) return false;
    const uint64_t epoch = memv2::engine().epoch();
    const auto& cached = player::g_transform_layout;
    if (cached.pid != proc::pid ||
        player::g_transform_layout_epoch != epoch ||
        cached.data_offset < 0 || cached.index_offset < 0 ||
        cached.entries_offset < 0 || cached.parents_offset < 0) {
        Vector3 position{};
        if (!player::native_transform_position(native, position)) return false;
    }
    const auto layout = player::g_transform_layout;
    if (layout.pid != proc::pid ||
        player::g_transform_layout_epoch != memv2::engine().epoch() ||
        layout.data_offset < 0 || layout.index_offset < 0 ||
        layout.entries_offset < 0 || layout.parents_offset < 0) return false;
    const uint64_t data = rpm<uint64_t>(native + uint64_t(layout.data_offset));
    const int index = rpm<int>(native + uint64_t(layout.index_offset));
    if (!plausible(data) || index < 0 || index > 8192) return false;
    const uint64_t entries = rpm<uint64_t>(data + uint64_t(layout.entries_offset));
    const uint64_t parents = rpm<uint64_t>(data + uint64_t(layout.parents_offset));
    if (!plausible(entries) || !plausible(parents) || entries == parents) return false;
    player::TransformEntry child{};
    if (!mem_read(entries + uint64_t(index) * sizeof(child), &child, sizeof(child)) ||
        !player::entry_valid(child)) return false;

    Vector4 parent_world(0.f, 0.f, 0.f, 1.f);
    int parent = rpm<int>(parents + uint64_t(index) * sizeof(int));
    int guard = 0;
    while (parent >= 0 && parent <= 8192 && guard++ < 128) {
        player::TransformEntry entry{};
        if (!mem_read(entries + uint64_t(parent) * sizeof(entry), &entry, sizeof(entry)) ||
            !player::entry_valid(entry)) return false;
        Vector4 parent_local = entry.rotation;
        if (!player::normalize_quaternion(parent_local)) return false;
        parent_world = player::quaternion_multiply(parent_local, parent_world);
        const int next = rpm<int>(parents + uint64_t(parent) * sizeof(int));
        if (next == parent) return false;
        parent = next;
    }
    if (guard >= 128 || parent < -1 ||
        !player::normalize_quaternion(parent_world)) return false;
    Vector4 wanted = desired;
    if (!player::normalize_quaternion(wanted)) return false;
    const Vector4 inverse(-parent_world.x, -parent_world.y,
                          -parent_world.z, parent_world.w);
    Vector4 local = player::quaternion_multiply(inverse, wanted);
    if (!player::normalize_quaternion(local) ||
        player::g_transform_layout_epoch != memv2::engine().epoch()) return false;
    return wpm<Vector4>(entries + uint64_t(index) * sizeof(player::TransformEntry) +
                        offsetof(player::TransformEntry, rotation), local);
}

// Verify the decoded world quaternion, not just the write system-call result.
// This is a readback check only; it cannot establish renderer/gameplay effect.
inline bool write_verified_world_rotation(uint64_t native,
                                          const Vector4& desired,
                                          float tolerance_degrees = 1.f,
                                          VerificationFailure* reason = nullptr) noexcept {
    if (reason) *reason = VerificationFailure::None;
    if (!std::isfinite(tolerance_degrees) || tolerance_degrees <= 0.f ||
        tolerance_degrees > 15.f || !obj_ptr(native)) {
        if (reason) *reason = VerificationFailure::InvalidInput;
        return false;
    }
    if (!write_world_rotation(native, desired)) {
        if (reason) *reason = VerificationFailure::TransformWriteRejected;
        return false;
    }
    Vector3 position{};
    Vector4 observed{};
    Vector4 expected = desired;
    if (!player::decode_transform_pose(native, position, observed)) {
        if (reason) *reason = VerificationFailure::PoseDecodeRejected;
        return false;
    }
    if (!player::normalize_quaternion(expected) ||
        !player::normalize_quaternion(observed)) {
        if (reason) *reason = VerificationFailure::InvalidQuaternion;
        return false;
    }
    const float dot = std::fabs(expected.x * observed.x + expected.y * observed.y +
                                expected.z * observed.z + expected.w * observed.w);
    if (!std::isfinite(dot)) {
        if (reason) *reason = VerificationFailure::InvalidQuaternion;
        return false;
    }
    constexpr float degrees_per_radian = 57.29577951308232f;
    const float error = 2.f * std::acos(std::clamp(dot, 0.f, 1.f)) * degrees_per_radian;
    if (!std::isfinite(error) || error > tolerance_degrees) {
        if (reason) *reason = VerificationFailure::WorldRotationMismatch;
        return false;
    }
    return true;
}

} // namespace aim_transform_writer
