#pragma once

// Independent feature calculations. Nothing in this file discovers addresses,
// reads a process, patches instructions, or asserts server authority.
#include "ammo_refill_policy.hpp"
#include "anti_aim_plan.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace others_core {

// Every snapshot refers to ONE local player and ONE scanner/session epoch.
struct Identity {
    int pid = -1;
    uint64_t library = 0;
    uint64_t epoch = 0;
    uint64_t player = 0;
    uint32_t player_id = 0;

    bool valid() const noexcept {
        return pid > 0 && library && epoch && player && player_id;
    }
    bool operator==(const Identity& b) const noexcept {
        return pid == b.pid && library == b.library && epoch == b.epoch &&
               player == b.player && player_id == b.player_id;
    }
};

struct AmmoObservation {
    bool validated = false;
    uint64_t weapon = 0;
    uint32_t weapon_id = 0;
    uint16_t magazine_rounds = 0;
};
struct MotionObservation {
    bool validated = false;
    // Horizontal X/Z axes in game world units per second (not pixels).
    float velocity_x = 0, velocity_z = 0;
    float input_x = 0, input_z = 0;   // User input, components in [-1, 1].
    float base_speed = 0;             // Validated nominal max speed, units/s.
    float dt_seconds = 0;             // Duration of this update, (0, 0.1].
};
struct CommandObservation {
    bool validated = false;
    // Only an outgoing, non-firing command may be changed; not the camera.
    bool firing = false;
    float pitch_deg = 0, yaw_deg = 0;
    double monotonic_ms = 0;
    uint32_t command_token = 0;
    bool secondary_attack = false;
    bool has_look = true;
    float move_x = 0, move_y = 0;
};
struct VisibilityObservation {
    bool validated = false;
    // Must be the player-authoritative visibility channel, NOT a viewmodel or
    // weapon-slot control. Target ownership must be established by evidence.
    bool authoritative = false;
    uint64_t owner = 0;
    bool visible = true;
};
struct Frame {
    Identity identity{};
    uint64_t sequence = 0;       // Strictly increasing within each epoch.
    bool alive = false;
    std::optional<AmmoObservation> ammo;
    std::optional<MotionObservation> motion;
    std::optional<CommandObservation> command;
    std::optional<VisibilityObservation> visibility;
};
struct Options {
    bool infinite_ammo = false;
    bool invisible = false;
    bool speed = false;
    bool anti_aim = false;
    float speed_multiplier = 1.25f; // [1, 2], applied only while input exists.
    float acceleration = 25.f;     // Maximum delta velocity per second.
    anti_aim_plan::Settings aim{};
};
struct AmmoAction { Identity id; uint64_t weapon; uint32_t weapon_id; uint16_t rounds; };
struct SpeedAction { Identity id; float velocity_x, velocity_z; };
struct AntiAimAction {
    Identity id;
    float pitch_deg, yaw_deg;
    uint32_t token = 0;
    float move_x = 0.f, move_y = 0.f;
};
struct VisibilityAction { Identity id; uint64_t owner; bool visible; };

// The real source must return false, never invented values, on acquisition
// failure. Fake sources below are for deterministic tests only.
class Source {
public:
    virtual ~Source() = default;
    virtual bool read(Frame& out) noexcept = 0;
};
class Actions {
public:
    virtual ~Actions() = default;
    virtual bool apply(const AmmoAction& action) noexcept = 0;
    virtual bool apply(const SpeedAction& action) noexcept = 0;
    virtual bool apply(const AntiAimAction& action) noexcept = 0;
    virtual bool apply(const VisibilityAction& action) noexcept = 0;
};

// One bounded target for horizontal motion; preserves max acceleration on
// an update and never writes jump, camera, or server-owned state directly.
inline std::optional<SpeedAction> speed_plan(const Identity& id,
                                             const MotionObservation& m,
                                             float multiplier,
                                             float acceleration) noexcept {
    if (!id.valid() || !m.validated || !std::isfinite(multiplier) ||
        multiplier < 1.f || multiplier > 2.f || !std::isfinite(acceleration) ||
        acceleration <= 0 || acceleration > 100.f ||
        !std::isfinite(m.velocity_x) || !std::isfinite(m.velocity_z) ||
        !std::isfinite(m.input_x) || !std::isfinite(m.input_z) ||
        !std::isfinite(m.base_speed) || !std::isfinite(m.dt_seconds) ||
        std::fabs(m.input_x) > 1.f || std::fabs(m.input_z) > 1.f ||
        m.base_speed <= 0 || m.base_speed > 30.f ||
        m.dt_seconds <= 0 || m.dt_seconds > 0.1f) return std::nullopt;
    const float input_norm = std::hypot(m.input_x, m.input_z);
    if (input_norm < 0.05f) return std::nullopt;
    const float desired_speed = m.base_speed * multiplier;
    const float desired_x = m.input_x / input_norm * desired_speed;
    const float desired_z = m.input_z / input_norm * desired_speed;
    const float delta_x = desired_x - m.velocity_x;
    const float delta_z = desired_z - m.velocity_z;
    const float delta_norm = std::hypot(delta_x, delta_z);
    if (!std::isfinite(delta_norm) || delta_norm < 0.00001f) return std::nullopt;
    const float scale = std::min(1.f, acceleration * m.dt_seconds / delta_norm);
    const float x = m.velocity_x + delta_x * scale;
    const float z = m.velocity_z + delta_z * scale;
    if (!std::isfinite(x) || !std::isfinite(z)) return std::nullopt;
    return SpeedAction{id, x, z};
}

// A ready controller only expresses explicit actions. A synthetic Actions
// implementation cannot imply that any game accepts those actions.
class Controller {
    Identity current_{};
    uint64_t last_sequence_ = 0;
    bool recovering_ = false;
    ammo_refill_policy::State ammo_{};
    anti_aim_plan::SerializerPlan aim_{};
    struct OwnedVisibility {
        Identity id{};
        uint64_t owner = 0;
        bool applied = false;
    } visibility_{};

    void reset_session() noexcept {
        ammo_refill_policy::clear(ammo_);
        aim_.reset();
        visibility_ = {};
        last_sequence_ = 0;
        recovering_ = false;
    }
    void mark_lost() noexcept {
        ammo_refill_policy::clear(ammo_);
        aim_.reset();
        last_sequence_ = 0;
        recovering_ = visibility_.applied;
    }
public:
    void reset() noexcept {
        reset_session();
        current_ = {};
    }

    // Returns false if the frame was rejected. Successful processing does not
    // assert any target action was accepted (see the Actions return values).
    bool process(const Frame& f, const Options& opt, Actions& target) noexcept {
        if (!f.identity.valid() || !f.alive || !f.sequence) {
            // Retain only a potential restore obligation, never stale data.
            mark_lost();
            return false;
        }
        if (!(f.identity == current_)) {
            reset_session();
            current_ = f.identity;
        }
        if (recovering_) {
            // After data loss, first try to restore a visibility change only
            // when the SAME player, owner and authority are freshly verified.
            const bool same_owner = f.visibility && f.visibility->validated &&
                f.visibility->authoritative && f.visibility->owner == visibility_.owner;
            if (!same_owner) {
                reset_session();
                return false;
            }
            if (!target.apply(VisibilityAction{f.identity, visibility_.owner, true}))
                return false; // Keep the restoration obligation for retry.
            reset_session();
            last_sequence_ = f.sequence;
            return false; // No new feature actions in the recovery frame.
        }
        if (f.sequence <= last_sequence_) return false;
        last_sequence_ = f.sequence;

        if (opt.infinite_ammo && f.ammo && f.ammo->validated) {
            const auto& a = *f.ammo;
            uint16_t desired = 0;
            if (ammo_refill_policy::observe(ammo_, f.identity.pid, f.identity.library,
                                             f.identity.player, f.identity.player_id,
                                             a.weapon, a.weapon_id, a.magazine_rounds, desired)) {
                // Never claim success when the target action fails.
                (void)target.apply(AmmoAction{f.identity, a.weapon, a.weapon_id, desired});
            }
        } else {
            ammo_refill_policy::clear(ammo_);
        }

        if (opt.speed && f.motion) {
            if (const auto plan = speed_plan(f.identity, *f.motion,
                                             opt.speed_multiplier, opt.acceleration))
                (void)target.apply(*plan);
        }
        if (opt.anti_aim && f.command && f.command->validated) {
            const auto& c = *f.command;
            const anti_aim_plan::OutgoingCommand command{
                c.command_token, c.has_look, c.firing, c.secondary_attack,
                {c.pitch_deg, c.yaw_deg}, c.move_x, c.move_y};
            const auto result = aim_.plan(command, c.monotonic_ms, opt.aim);
            if (result.valid && result.changed && !c.firing && !c.secondary_attack)
                (void)target.apply(AntiAimAction{
                    f.identity, result.outgoing.look.pitch, result.outgoing.look.yaw,
                    result.outgoing.token, result.outgoing.move_x, result.outgoing.move_y});
        } else {
            aim_.reset();
        }

        const bool valid_visibility = f.visibility && f.visibility->validated &&
            f.visibility->authoritative && f.visibility->owner;
        if (visibility_.applied &&
            (!valid_visibility || visibility_.owner != f.visibility->owner)) {
            // The previous owner is now stale; never restore through it.
            visibility_ = {};
        }
        if (visibility_.applied && (!opt.invisible) && valid_visibility) {
            if (target.apply(VisibilityAction{f.identity, visibility_.owner, true}))
                visibility_ = {};
        } else if (opt.invisible && valid_visibility && !visibility_.applied &&
                   f.visibility->visible) {
            if (target.apply(VisibilityAction{f.identity, f.visibility->owner, false}))
                visibility_ = {f.identity, f.visibility->owner, true};
        }
        return true;
    }

    // The adapter is mandatory even for off: the live identity and owner must
    // still be checked before a visibility restoration can be attempted.
    bool tick(const Options& opt, Source& source, Actions& actions) noexcept {
        Frame frame{};
        if (!source.read(frame)) {
            mark_lost();
            return false;
        }
        return process(frame, opt, actions);
    }
};
} // namespace others_core
