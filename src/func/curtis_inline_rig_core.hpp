#pragma once
// Curtis camera rig: two local quaternions stored inline in the same
// small TransformHierarchy. Unlike character bones, no entries/parents
// pointer arrays exist for this rig.
// Layout candidates below originate from Curtis' measured 1.1.0 rig.
#include "curtis_axis_core.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <initializer_list>

namespace vision_curtis_axes {
namespace inline_rig {

enum class Failure {
    None, Managed, Native, Hierarchy, Index, Quaternion,
    YawMismatch, SessionChanged, SnapshotChanged,
    PitchWrite, PitchReadback, YawWrite, YawReadback, Rollback
};
inline const char* failure_name(Failure f) noexcept {
    switch (f) {
        case Failure::None: return "none";
        case Failure::Managed: return "managed";
        case Failure::Native: return "native";
        case Failure::Hierarchy: return "hierarchy";
        case Failure::Index: return "index";
        case Failure::Quaternion: return "quaternion";
        case Failure::YawMismatch: return "yaw-mismatch";
        case Failure::SessionChanged: return "session-changed";
        case Failure::SnapshotChanged: return "snapshot-changed";
        case Failure::PitchWrite: return "pitch-write";
        case Failure::PitchReadback: return "pitch-readback";
        case Failure::YawWrite: return "yaw-write";
        case Failure::YawReadback: return "yaw-readback";
        case Failure::Rollback: return "rollback";
    }
    return "unknown";
}
struct Snapshot {
    std::uint64_t managed_pitch{}, managed_yaw{};
    std::uint64_t native_pitch{}, native_yaw{}, hierarchy{};
    std::uint64_t pitch_address{}, yaw_address{};
    std::int32_t pitch_index{-1}, yaw_index{-1};
    std::uint32_t stride{};
    Quaternion pitch{}, yaw{};
};
struct Result {
    Failure failure{Failure::None};
    bool pitch_written{}, yaw_written{};
    std::uint32_t stride{};
    explicit operator bool() const noexcept {
        return failure == Failure::None && pitch_written && yaw_written;
    }
};
inline bool address_ok(std::uint64_t address, std::uint64_t extra = 0) noexcept {
    return address >= 0x10000ull && address < 0x0000800000000000ull &&
           extra < 0x100000ull &&
           address <= std::numeric_limits<std::uint64_t>::max() - extra;
}
template<class Read, class T>
inline bool read_value(Read& read, std::uint64_t address, T& out) noexcept {
    return address_ok(address, sizeof(T)) && read(address, &out, sizeof(T));
}
// The two measured Curtis candidates differ only in the entry stride.
// Both have a quaternion at hierarchy + 0xA0 + stride * index.
template<class Read>
inline Failure resolve(Read& read, std::uint64_t pitch_managed,
                       std::uint64_t yaw_managed, float current_yaw,
                       Snapshot& out) noexcept {
    out = {};
    if (!address_ok(pitch_managed) || !address_ok(yaw_managed) ||
        pitch_managed == yaw_managed || !std::isfinite(current_yaw))
        return Failure::Managed;
    out.managed_pitch = pitch_managed;
    out.managed_yaw = yaw_managed;
    if (!read_value(read, pitch_managed + 0x10, out.native_pitch) ||
        !read_value(read, yaw_managed + 0x10, out.native_yaw) ||
        !address_ok(out.native_pitch) || !address_ok(out.native_yaw) ||
        out.native_pitch == out.native_yaw) return Failure::Native;
    std::uint64_t hp = 0, hy = 0;
    if (!read_value(read, out.native_pitch + 0x28, hp) ||
        !read_value(read, out.native_yaw + 0x28, hy) ||
        !address_ok(hp) || hp != hy) return Failure::Hierarchy;
    out.hierarchy = hp;
    if (!read_value(read, out.native_pitch + 0x30, out.pitch_index) ||
        !read_value(read, out.native_yaw + 0x30, out.yaw_index) ||
        out.pitch_index != 1 || out.yaw_index != 0) return Failure::Index;
    Failure candidate = Failure::Quaternion;
    for (std::uint32_t stride : {0x30u, 0x20u}) {
        const std::uint64_t paddr = hp + 0xA0ull + stride * out.pitch_index;
        const std::uint64_t yaddr = hp + 0xA0ull + stride * out.yaw_index;
        Quaternion p{}, y{};
        if (paddr == yaddr || !read_value(read, paddr, p) ||
            !read_value(read, yaddr, y) ||
            !pitch_shape(p) || !yaw_shape(y)) continue;
        if (std::fabs(wrap(yaw_degrees(y) - current_yaw)) > 12.f) {
            candidate = Failure::YawMismatch;
            continue;
        }
        out.pitch_address = paddr;
        out.yaw_address = yaddr;
        out.pitch = p;
        out.yaw = y;
        out.stride = stride;
        return Failure::None;
    }
    return candidate;
}

template<class Read, class Write, class Session>
inline Result apply(Read&& read_fn, Write&& write_fn, Session&& session_current,
                    std::uint64_t pitch_managed, std::uint64_t yaw_managed,
                    float pitch_degrees, float yaw_degrees_target,
                    float current_yaw) noexcept {
    auto& read = read_fn;
    auto& write = write_fn;
    auto& session = session_current;
    Result result{};
    Snapshot found{};
    result.failure = resolve(read, pitch_managed, yaw_managed, current_yaw, found);
    if (result.failure != Failure::None) return result;
    result.stride = found.stride;
    const Pair planned = plan(pitch_degrees, yaw_degrees_target,
                               found.pitch, found.yaw, current_yaw);
    if (!planned.valid) { result.failure = Failure::Quaternion; return result; }
    auto current_snapshot = [&]() noexcept {
        Snapshot current{};
        const Failure f = resolve(read, pitch_managed, yaw_managed, current_yaw, current);
        return f == Failure::None && current.native_pitch == found.native_pitch &&
               current.native_yaw == found.native_yaw &&
               current.hierarchy == found.hierarchy && current.stride == found.stride &&
               current.pitch_address == found.pitch_address &&
               current.yaw_address == found.yaw_address &&
               current.pitch.x == found.pitch.x && current.pitch.y == found.pitch.y &&
               current.pitch.z == found.pitch.z && current.pitch.w == found.pitch.w &&
               current.yaw.x == found.yaw.x && current.yaw.y == found.yaw.y &&
               current.yaw.z == found.yaw.z && current.yaw.w == found.yaw.w;
    };
    if (!session()) { result.failure = Failure::SessionChanged; return result; }
    if (!current_snapshot()) { result.failure = Failure::SnapshotChanged; return result; }
    auto exact = [&](std::uint64_t address, const Quaternion& expect) noexcept {
        Quaternion actual{};
        return read_value(read, address, actual) &&
               actual.x == expect.x && actual.y == expect.y &&
               actual.z == expect.z && actual.w == expect.w;
    };
    auto restore = [&]() noexcept {
        if (!session()) return false;
        const bool restore_yaw = write(found.yaw_address, &found.yaw, sizeof(found.yaw));
        const bool restore_pitch = write(found.pitch_address, &found.pitch, sizeof(found.pitch));
        return restore_yaw && restore_pitch;
    };
    if (!write(found.pitch_address, &planned.pitch, sizeof(planned.pitch))) {
        result.failure = Failure::PitchWrite; return result;
    }
    result.pitch_written = true;
    if (!exact(found.pitch_address, planned.pitch)) {
        result.failure = restore() ? Failure::PitchReadback : Failure::Rollback;
        result.pitch_written = false;
        return result;
    }
    if (!session()) { result.failure = Failure::SessionChanged; return result; }
    // Revalidate the yaw position just before committing the second axis.
    if (!exact(found.yaw_address, found.yaw)) {
        result.failure = restore() ? Failure::SnapshotChanged : Failure::Rollback;
        result.pitch_written = false;
        return result;
    }
    if (!write(found.yaw_address, &planned.yaw, sizeof(planned.yaw))) {
        result.failure = restore() ? Failure::YawWrite : Failure::Rollback;
        result.pitch_written = false;
        return result;
    }
    result.yaw_written = true;
    if (!exact(found.yaw_address, planned.yaw)) {
        result.failure = restore() ? Failure::YawReadback : Failure::Rollback;
        result.pitch_written = result.yaw_written = false;
        return result;
    }
    return result;
}
} // namespace inline_rig
} // namespace vision_curtis_axes
