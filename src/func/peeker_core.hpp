#pragma once
#include "../other/vector3.h"
#include <cmath>
#include <vector>
#include <cfloat>
#include <algorithm>
#include <cstdint>
namespace peeker_core {
struct target{uint64_t id=0;Vector3 point{},velocity{};};
enum class phase{idle,searching,outbound,holding,returning,blocked};
struct shot_tracker {uint64_t epoch=0,owner=0;int weapon=-1,ammo=-1;bool observe(uint64_t e,uint64_t p,int w,int a){bool fired=epoch==e&&owner==p&&weapon==w&&ammo>=0&&a>=0&&a<ammo;epoch=e;owner=p;weapon=w;ammo=a;return fired;}};
struct state{
 phase stage=phase::idle;uint64_t epoch=0,owner=0,target_id=0;Vector3 anchor{},goal{},side{};bool latched=false;long long planned=0,exposed=0,started=0,eligible_at=0,checked=0;float travel=0;unsigned cycles=0;
 void reset(){*this={};}
 bool engaged()const{return stage==phase::outbound||stage==phase::holding;}
 const char* label()const{switch(stage){case phase::searching:return "Waiting for opening";case phase::outbound:return "Peeking";case phase::holding:return "Holding angle";case phase::returning:return "Returning";case phase::blocked:return "Path blocked";default:return "Hold PEEK";}}
 template<class Walk,class Hit>Vector3 update(long long now,uint64_t world,uint64_t player,bool held,bool manual,bool shot,const Vector3& pos,const Vector3& eye,const Vector3& right,const std::vector<target>& targets,float range,float hold_ms,Walk walk,Hit hit,bool repeat=true,float delay_ms=150){
  if(epoch!=world||owner!=player){reset();epoch=world;owner=player;}
  if(manual){stage=phase::idle;latched=held;target_id=0;return{};}
  if(!held){latched=false;if(engaged())stage=phase::returning;else if(stage==phase::searching||stage==phase::blocked)stage=phase::idle;}
  if(held&&!latched&&stage==phase::idle){anchor=goal=pos;side={right.x,0,right.z};float n=Vector3::Magnitude(side);if(n<.5f)return{};side=side/n;latched=true;stage=phase::searching;planned=0;started=now;}
  if (engaged() && (shot || now - started > 5000 || ((now - exposed > hold_ms) && stage == phase::holding))) stage = phase::returning;
  if(stage==phase::holding&&now-checked>=100){checked=now;bool available=false;for(const auto& t:targets)if(t.id==target_id&&hit(eye,t.point)<FLT_MAX){available=true;break;}if(!available)stage=phase::returning;}
  if(stage==phase::searching&&now>=eligible_at&&now-planned>=100){planned=now;float score=FLT_MAX;uint64_t chosen=0;Vector3 destination{};range=std::clamp(range,.3f,2.f);
   for(int step=1;step<=8;++step){float offset=float((step+1)/2)*range*.25f*(step&1?1.f:-1.f);auto candidate=anchor+side*offset;if(!walk(anchor,candidate))continue;auto from=eye+(candidate-pos);
    for(size_t i=0;i<targets.size()&&i<16;++i){float loss=hit(from,targets[i].point),future=hit(from,targets[i].point+targets[i].velocity*.15f);if((!std::isfinite(loss)||loss<0||loss>=FLT_MAX)&&(!std::isfinite(future)||future<0||future>=FLT_MAX))continue;float cost=std::fabs(offset)+(loss>=FLT_MAX?.25f:loss*.002f)+(future>=FLT_MAX?.35f:0.f);if(cost<score){score=cost;chosen=targets[i].id;destination=candidate;}}
   }
   if(chosen){target_id=chosen;goal=destination;stage=phase::outbound;started=now;}
  }
  if(stage==phase::outbound){auto delta=goal-pos;delta.y=0;if(Vector3::Magnitude(delta)<.12f){stage=phase::holding;exposed=checked=now;}else if(!walk(pos,goal)){stage=phase::returning;}}
  if(stage==phase::returning){auto delta=anchor-pos;delta.y=0;if(Vector3::Magnitude(delta)<.1f){++cycles;stage=held&&repeat?phase::searching:phase::idle;target_id=0;eligible_at=now+static_cast<long long>(std::clamp(delay_ms,50.f,700.f));planned=now;return{};}if(!walk(pos,anchor)){stage=phase::blocked;target_id=0;return{};}}
  if(stage!=phase::outbound&&stage!=phase::returning)return{};
  auto delta=(stage==phase::returning?anchor:goal)-pos;delta.y=0;float n=Vector3::Magnitude(delta);travel=n;if(n<.001f)return{};
  return delta/n*std::clamp(n/.18f,.5f,1.f);
 }
};
}
