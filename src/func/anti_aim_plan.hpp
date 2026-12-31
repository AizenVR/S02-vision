#pragma once
// Pure, bounded mathematical preview adapted from user-provided antiaim.hpp.
// Source reference: @imguisource_bot / @ImGui_Source_FIXNEY / @il2cpp_src.
// No process hooks or game command writes are performed by this module.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace anti_aim_plan {
struct Settings {
    int yaw_mode = 0;  // backward, jitter, spin, none, sway, random, 3-way, step spin
    int pitch_mode = 0; // camera, up, down, level, up-down, smooth
    float yaw_offset = 0.f;
    float spin_speed = 180.f; // degrees per second
    float jitter_angle = 65.f; // degrees
    float jitter_rate = 8.f; // switches per second
};
struct Angles {
    float pitch = 0.f;
    float yaw = 0.f;
};
struct Result {
    bool valid = false;
    Angles angles{};
};
inline bool valid(const Settings& s) noexcept {
    return s.yaw_mode >= 0 && s.yaw_mode <= 7 &&
           s.pitch_mode >= 0 && s.pitch_mode <= 5 &&
           std::isfinite(s.yaw_offset) && std::fabs(s.yaw_offset) <= 180.f &&
           std::isfinite(s.spin_speed) && s.spin_speed >= 30.f && s.spin_speed <= 720.f &&
           std::isfinite(s.jitter_angle) && s.jitter_angle >= 0.f && s.jitter_angle <= 90.f &&
           std::isfinite(s.jitter_rate) && s.jitter_rate >= 1.f && s.jitter_rate <= 40.f;
}
inline uint32_t phase_hash(uint32_t tick) noexcept {
    uint32_t v=tick+0x9e3779b9u;
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}
inline Result preview(Angles real, double now_ms, const Settings& s) noexcept {
    if (!valid(s) || !std::isfinite(real.pitch) || !std::isfinite(real.yaw) ||
        !std::isfinite(now_ms) || now_ms < 0 || now_ms > 1.0e9) return {};
    const double seconds=now_ms/1000.0;
    const auto tick=static_cast<uint32_t>(seconds*8.0);
    double yaw=real.yaw+(s.yaw_mode==3 ? 0.0 : s.yaw_offset);
    switch(s.yaw_mode) {
    case 1: yaw+=static_cast<uint32_t>(seconds*s.jitter_rate)&1u ?
                      s.jitter_angle : -s.jitter_angle;break;
    case 2: yaw+=std::fmod(seconds*s.spin_speed,360.0);break;
    case 4: {
        const double c=std::fmod(seconds,1.0);
        yaw+=(c<.5 ? c*4.0-1.0 : 3.0-c*4.0)*s.jitter_angle;
        break;
    }
    case 5: yaw+=(double(phase_hash(tick)&65535u)/32767.5-1.0)*s.jitter_angle;break;
    case 6: yaw+=(int(tick%3u)-1)*s.jitter_angle;break;
    case 7: {
        const double spin=std::fmod(seconds*s.spin_speed,360.0);
        yaw+=std::floor(spin/45.0)*45.0;
        break;
    }
    default: break;
    }
    float pitch=real.pitch;
    switch(s.pitch_mode) {
    case 1: pitch=-89.f;break;
    case 2: pitch=89.f;break;
    case 3: pitch=0.f;break;
    case 4: pitch=(tick&1u)?89.f:-89.f;break;
    case 5: pitch=static_cast<float>(std::sin((std::fmod(seconds*.5,1.0)*2.0-1.0)*
                     3.14159265358979323846)*60.0);break;
    default: break;
    }
    return {true,{pitch,static_cast<float>(std::remainder(yaw,360.0))}};
}
// A detached, outgoing-command representation. The source retains ownership
// of the game's original object and passes a copy to the serializer adapter.
// Coordinates: degrees for angles, two independent movement axes in [-1, 1].
struct OutgoingCommand {
    uint32_t token = 0;
    bool has_look = false;
    bool attack = false;
    bool secondary_attack = false;
    Angles look{};
    float move_x = 0.f;
    float move_y = 0.f;
};
struct CopyResult {
    bool valid = false;
    bool changed = false;
    OutgoingCommand outgoing{};
};
inline bool command_valid(const OutgoingCommand& command) noexcept {
    return std::isfinite(command.look.pitch) && std::isfinite(command.look.yaw) &&
           command.look.pitch >= -90.f && command.look.pitch <= 90.f &&
           command.look.yaw >= -360.f && command.look.yaw <= 360.f &&
           std::isfinite(command.move_x) && std::isfinite(command.move_y) &&
           std::fabs(command.move_x) <= 1.001f &&
           std::fabs(command.move_y) <= 1.001f;
}

// Match the reference's yaw-only movement compensation: changing the outgoing
// view must not rotate the player's intended world-space movement.
// No original command, local camera, or predicted state is modified here.
inline CopyResult copy_for_serializer(const OutgoingCommand& command,
                                      double now_ms, const Settings& settings) noexcept {
    if (!command_valid(command) || !valid(settings) ||
        !std::isfinite(now_ms) || now_ms < 0.0) return {};
    CopyResult out{true, false, command};
    if (command.attack || command.secondary_attack || !command.has_look)
        return out;
    const auto angles = preview(command.look, now_ms, settings);
    if (!angles.valid) return {};
    const float radians = (command.look.yaw - angles.angles.yaw) *
                          0.017453292519943295769f;
    const float sine = std::sin(radians);
    const float cosine = std::cos(radians);
    const float x = cosine * command.move_x + sine * command.move_y;
    const float y = -sine * command.move_x + cosine * command.move_y;
    if (!std::isfinite(x) || !std::isfinite(y)) return {};
    out.outgoing.look = angles.angles;
    out.outgoing.move_x = x;
    out.outgoing.move_y = y;
    out.changed = true;
    return out;
}

// Repeated serializations of the same token must receive the same command.
// Attack always wins over an older cached non-attack result. Reset on epoch,
// respawn, game restart, or session loss; this cache is not runtime state.
class SerializerPlan {
    struct Entry {
        bool valid = false;
        bool attack_locked = false;
        uint32_t token = 0;
        OutgoingCommand source{};
        OutgoingCommand outgoing{};
    };
    static bool identical(const OutgoingCommand& a,
                          const OutgoingCommand& b) noexcept {
        return a.token == b.token && a.has_look == b.has_look &&
               a.attack == b.attack &&
               a.secondary_attack == b.secondary_attack &&
               a.look.pitch == b.look.pitch && a.look.yaw == b.look.yaw &&
               a.move_x == b.move_x && a.move_y == b.move_y;
    }
    std::array<Entry, 256> entries_{};
public:
    void reset() noexcept { entries_ = {}; }
    CopyResult plan(const OutgoingCommand& source, double now_ms,
                    const Settings& settings) noexcept {
        if (!command_valid(source)) return {};
        Entry& entry = entries_[source.token & 255u];
        if (source.attack || source.secondary_attack) {
            entry = {true, true, source.token, source, source};
            return {true, false, source};
        }
        // The same token may be serialized again after the attack flag is
        // cleared. Preserve the shot lock without replaying the old attack.
        if (entry.valid && entry.token == source.token && entry.attack_locked)
            return {true, false, source};
        // Reuse only an identical snapshot. Reusing a token with changed
        // movement, look presence or angles must never replay stale input.
        if (entry.valid && entry.token == source.token && identical(entry.source, source))
            return {true, entry.outgoing.has_look &&
                    (entry.outgoing.look.pitch != source.look.pitch ||
                     entry.outgoing.look.yaw != source.look.yaw ||
                     entry.outgoing.move_x != source.move_x ||
                     entry.outgoing.move_y != source.move_y), entry.outgoing};
        const auto result = copy_for_serializer(source, now_ms, settings);
        if (result.valid) entry = {true, false, source.token, source, result.outgoing};
        return result;
    }
};
} // namespace anti_aim_plan
