#pragma once
#include "trajectory.hpp"
#include "../../../../Shared/Math/Source/curves.hpp"

namespace xuwyx::recovered {
struct GrenadeMotion {
    float drag;
    float restitution;
    float tangent_boost;
    float gravity;
};
struct GrenadeDefinition {
    GrenadeMotion before_bounces;
    GrenadeMotion after_bounces;
    std::int32_t initial_bounces;
    Curve speed_restitution;
    Curve slope_restitution;
    float collision_radius;
};
struct CollisionHit {
    Vec3 normal{};
    float distance{};
    bool hit{};
};
class CollisionTrace {
public:
    virtual ~CollisionTrace() = default;
    virtual CollisionHit trace(float radius,float distance,
                               const Vec3& origin,const Vec3& direction) const = 0;
};
struct GrenadeLaunch { Vec3 position, velocity; };
struct GrenadeSimulation {
    TrajectorySnapshot trajectory;
    float duration{};
};
// The original native limit and float constants were recovered by executing its
// protected constant constructors, not selected as new tuning values.
constexpr std::int32_t maximum_grenade_steps = 1024;
int grenade_step_count(float duration,float tick,int maximum=maximum_grenade_steps) noexcept;
// Full integration/bounce loop from native 0x2c9564; game collider discovery
// belongs to the CollisionTrace implementation supplied by the caller.
bool simulate_grenade(float duration,std::uint8_t type,float tick,const GrenadeLaunch& launch,
                      const GrenadeDefinition* definition,const CollisionTrace& collisions,
                      GrenadeSimulation& output);
}
