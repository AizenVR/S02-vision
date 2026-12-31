#include "grenade_physics.hpp"
#include <cmath>
#include <limits>

namespace xuwyx::recovered {
namespace {
float length(const Vec3& v) noexcept {
    return std::sqrt(std::fma(v.y,v.y,std::fma(v.x,v.x,v.z*v.z)));
}
float dot(const Vec3& a,const Vec3& b) noexcept {
    return std::fma(a.z,b.z,std::fma(a.x,b.x,a.y*b.y));
}
bool finite(const Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
Vec3 normalized(const Vec3& v,float epsilon) noexcept {
    const float magnitude=length(v);
    return magnitude>epsilon ? Vec3{v.x/magnitude,v.y/magnitude,v.z/magnitude} : Vec3{};
}
float curve_value(const Curve& curve,float value) noexcept {
    float result=0;
    return std::isfinite(value) && evaluate_curve(value,curve,result) ? result : 0;
}
float clamp_unit(float value) noexcept {
    return value<0 ? 0 : value>1 ? 1 : value;
}
}

int grenade_step_count(float duration,float tick,int maximum) noexcept {
    if (!(tick>0) || !std::isfinite(duration) || !std::isfinite(tick) || maximum<1) return 1;
    const float estimate=duration/tick;
    int index=estimate<static_cast<float>(maximum) ? static_cast<int>(estimate) : maximum;
    while (index>=1 && duration<tick*static_cast<float>(index)) --index;
    int count=index+1;
    while (count<maximum && !(duration<tick*static_cast<float>(count))) ++count;
    if (count>maximum) count=maximum;
    return count<1 ? 1 : count;
}

bool simulate_grenade(float duration,std::uint8_t type,float tick,const GrenadeLaunch& launch,
                      const GrenadeDefinition* definition,const CollisionTrace& collisions,
                      GrenadeSimulation& output) {
    output={};
    if (!definition || type==0 || !(duration>0) || !(tick>0)
        || !std::isfinite(tick) || !std::isfinite(duration)
        || !finite(launch.position) || !finite(launch.velocity)) return false;
    constexpr float trace_padding=0.0001f;
    constexpr float contact_padding=0.0002f;
    constexpr float direction_epsilon=0.00001f;
    constexpr float normal_epsilon=1.0e-15f;
    constexpr float stop_normal_y=0.8f;
    constexpr float stop_speed=2.0f;
    constexpr float type4_ground_y=0.7998046875f;
    constexpr float maximum_restitution=0.99f;
    constexpr float maximum_slope=90.0f;
    constexpr float radians_to_degrees=57.29578f;
    const int steps=grenade_step_count(duration,tick);
    output.trajectory.points.reserve(static_cast<std::size_t>(steps)+1);
    Vec3 position=launch.position,velocity=launch.velocity;
    output.trajectory.points.push_back(position);
    int bounce_count=0;
    int end_step=steps;
    for (int step=1;step<=steps;++step) {
        const auto& motion = bounce_count>=definition->initial_bounces
            ? definition->after_bounces : definition->before_bounces;
        const float damping=std::fmax(0.0f,std::fmin(1.0f-tick*motion.drag,1.0f));
        const Vec3 integrated_velocity{velocity.x*damping,
            std::fma(tick,motion.gravity,velocity.y)*damping,velocity.z*damping};
        const Vec3 integrated_position{std::fma(integrated_velocity.x,tick,position.x),
            std::fma(integrated_velocity.y,tick,position.y),std::fma(tick,integrated_velocity.z,position.z)};
        const Vec3 movement{integrated_position.x-position.x,integrated_position.y-position.y,
                            integrated_position.z-position.z};
        const float distance=length(movement)+trace_padding;
        const Vec3 direction=normalized(normalized(movement,direction_epsilon),direction_epsilon);
        CollisionHit hit=collisions.trace(definition->collision_radius,distance,position,direction);
        Vec3 next_position=position;
        if (hit.hit) {
            const float travelled=hit.distance-contact_padding;
            if (travelled>0) {
                next_position={std::fma(direction.x,travelled,position.x),
                               std::fma(direction.y,travelled,position.y),
                               std::fma(travelled,direction.z,position.z)};
            }
        } else {
            hit=collisions.trace(0,distance+definition->collision_radius,position,direction);
            if (!hit.hit) next_position=integrated_position;
        }
        bool stopped=false;
        if (hit.hit) {
            float horizontal_restitution,vertical_restitution;
            if (bounce_count<definition->initial_bounces) {
                horizontal_restitution=vertical_restitution=motion.restitution;
            } else {
                const float normal_length=length(hit.normal);
                float slope=0;
                if (normal_length>=normal_epsilon) {
                    const float cosine=std::fmax(-1.0f,std::fmin(hit.normal.y/normal_length,1.0f));
                    slope=radians_to_degrees*static_cast<float>(std::acos(static_cast<double>(cosine)));
                }
                const float slope_mix=clamp_unit(curve_value(definition->slope_restitution,
                                                             std::fmin(slope,maximum_slope)));
                const float speed_value=curve_value(definition->speed_restitution,std::abs(velocity.y));
                horizontal_restitution=std::fmin(definition->after_bounces.restitution,maximum_restitution);
                vertical_restitution=std::fmin(std::fma(slope_mix,
                    definition->after_bounces.restitution-speed_value,speed_value),maximum_restitution);
            }
            const float reflection_scale=dot(velocity,hit.normal)*-2.0f;
            const Vec3 reflected{
                std::fma(hit.normal.x,reflection_scale,velocity.x)*horizontal_restitution,
                std::fma(hit.normal.y,reflection_scale,velocity.y)*vertical_restitution,
                std::fma(hit.normal.z,reflection_scale,velocity.z)*horizontal_restitution};
            Vec3 tangent=reflected;
            const float normal_squared=dot(hit.normal,hit.normal);
            if (normal_squared>=std::numeric_limits<float>::denorm_min()) {
                const float projection=dot(reflected,hit.normal)/normal_squared;
                tangent={reflected.x-hit.normal.x*projection,
                         reflected.y-hit.normal.y*projection,
                         reflected.z-hit.normal.z*projection};
            }
            const Vec3 bounced{
                std::fma(tangent.x,motion.tangent_boost,reflected.x),
                std::fma(tangent.y,motion.tangent_boost,reflected.y),
                std::fma(tangent.z,motion.tangent_boost,reflected.z)};
            stopped=hit.normal.y>stop_normal_y && length(velocity)<stop_speed;
            velocity=bounced;
            ++bounce_count;
        } else velocity=integrated_velocity;
        position=next_position;
        output.trajectory.points.push_back(position);
        if (hit.hit) {
            output.trajectory.bounce_indices.push_back(static_cast<std::uint32_t>(step));
            if ((type==3 && stopped) || (type==4 && hit.normal.y>type4_ground_y)) {
                end_step=step;
                break;
            }
        }
        if (stopped) break;
    }
    output.trajectory.endpoint=position;
    output.duration=tick*static_cast<float>(end_step);
    return finite(position);
}
}
