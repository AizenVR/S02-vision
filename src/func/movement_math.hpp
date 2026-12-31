#pragma once
#include <cmath>
#include <algorithm>
namespace movement_math {
struct vec {float x=0,y=0;};
inline float wrap(float x){return std::remainder(x,360.f);}
inline bool finite(vec v){return std::isfinite(v.x)&&std::isfinite(v.y);}
inline vec normalize(vec v){const float n=std::hypot(v.x,v.y);return n>.00001f?vec{v.x/n,v.y/n}:vec{};}
// hlu.irha: add min(AirAcceleration*dt, AirSpeed-dot(velocity,wish)) along wish.
inline vec strafe(vec velocity,float view_yaw,vec input,float acceleration,float air_speed,float dt,int side,float strength){
 if(!finite(velocity)||!finite(input)||!std::isfinite(view_yaw)||!std::isfinite(acceleration)||!std::isfinite(air_speed)||!std::isfinite(dt)||!std::isfinite(strength)||dt<=0||dt>.1f||acceleration<0||acceleration>1000||air_speed<=0||air_speed>30)return input;
 const float speed=std::hypot(velocity.x,velocity.y);if(speed<.5f)return input;
 constexpr float rad=.0174532925199433f,deg=57.295779513f;
 const float velocity_yaw=std::atan2(velocity.x,velocity.y)*deg;
 const float step=std::min(acceleration*dt,air_speed);
 const float ideal=std::acos(std::clamp((air_speed-step)/speed,0.f,1.f))*deg;
 const float relative=wrap(velocity_yaw+(side>=0?ideal:-ideal)-view_yaw)*rad;
 const vec target{std::sin(relative),std::cos(relative)};
 const float blend=std::clamp(strength,0.f,100.f)*.01f;
 return normalize({input.x*(1-blend)+target.x*blend,input.y*(1-blend)+target.y*blend});
}
inline int auto_side(vec velocity,float view_yaw,vec physical,unsigned sequence){
 const float desired=view_yaw+std::atan2(physical.x,physical.y)*57.295779513f;
 const float current=std::atan2(velocity.x,velocity.y)*57.295779513f;
 const float error=wrap(desired-current);
 if(std::fabs(error)>.75f)return error>0?1:-1;
 return sequence%2?1:-1;
}
struct state {
 long long last_jump=0,at=0;float last_yaw=0;bool initialized=false,was_ground=true;int side=1;
 void reset(){*this={};}
 void observe(long long now,bool ground,float yaw,vec input,int mode){
  if(!initialized||now-at>250||now<=at){initialized=true;last_yaw=yaw;was_ground=ground;at=now;return;}
  const bool takeoff=was_ground&&!ground;if(takeoff)side=-side;
  const float turn=wrap(yaw-last_yaw);
  if(mode==0){if(std::fabs(turn)>.08f&&std::fabs(turn)<30)side=turn>0?1:-1;}
  at=now;last_yaw=yaw;was_ground=ground;
 }
 bool jump(long long now,bool ground,bool active,bool moving){return ground&&active&&moving&&(last_jump==0||now-last_jump>=90);}
 void jumped(long long now){last_jump=now;}
};
}
