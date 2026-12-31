using u32=unsigned;using u64=unsigned long long;
#include "movement_ground.hpp"
#include "movement_cache_contract.hpp"
#include "hook_generation.hpp"
struct MoveTime{float time,dt;};struct MoveVec{float x,y,z;};
struct MoveSettings{u32 sequence,enabled,epoch,deadline;u64 physics,original;u32 bhop,strafe,activation,mode;float min_speed,strength,pad[2];};
struct MoveTelemetry{u64 calls,jumps,strafes;u32 token,ground;float speed,peak,raw_x,raw_y,out_x,out_y,yaw,dt;};
struct MoveEntry{
 u32 token,valid,jump,config;
 float x,y,source_x,source_y,source_yaw,source_dt;
 u32 source_jump,contact;
};
struct MoveData{MoveSettings settings;MoveTelemetry telemetry;MoveEntry cache[movement_cache_contract::kCapacity];};
static_assert(sizeof(MoveSettings)==64&&sizeof(MoveTelemetry)==64);
static_assert(sizeof(MoveEntry)==movement_cache_contract::kEntryBytes);
static_assert(sizeof(MoveData)==128+movement_cache_contract::kBytes);
static_assert(__builtin_offsetof(MoveData, cache)==0x80);
extern "C" MoveData movement_data;
__asm__(".pushsection .payload_data,\"aw\"\n.balign 16\n.global movement_data\nmovement_data:\n.zero 12416\n.popsection\n");
static inline __attribute__((always_inline)) float clampf(float v,float lo,float hi){return v<lo?lo:v>hi?hi:v;}
static inline __attribute__((always_inline)) float absf(float v){return v<0?-v:v;}
static inline __attribute__((always_inline)) float rootf(float value){
#if defined(__aarch64__)
 float result;__asm__("fsqrt %s0, %s1" : "=w"(result) : "w"(value));return result;
#else
 return __builtin_sqrtf(value);
#endif
}
static inline __attribute__((always_inline)) bool move_finite(float v){return v==v&&v<1000000&&v>-1000000;}
static inline __attribute__((always_inline)) float sine(float x){const float z=x*x;return x*(1.f+z*(-1.f/6.f+z*(1.f/120.f+z*(-1.f/5040.f+z*(1.f/362880.f+z*(-1.f/39916800.f+z/6227020800.f))))));}
static inline __attribute__((always_inline)) float cosine(float x){const float z=x*x;return 1.f+z*(-.5f+z*(1.f/24.f+z*(-1.f/720.f+z*(1.f/40320.f+z*(-1.f/3628800.f+z*(1.f/479001600.f-z/87178291200.f))))));}
static inline __attribute__((always_inline)) u32 move_hash(u32 seed,const unsigned char* bytes,unsigned count){
 for(unsigned i=0;i<count;++i){seed^=bytes[i];seed*=16777619u;}
 return seed;
}
static inline __attribute__((always_inline)) u32 move_config(const MoveSettings& s){
 u32 h=move_hash(2166136261u,reinterpret_cast<const unsigned char*>(&s.epoch),4);
 h=move_hash(h,reinterpret_cast<const unsigned char*>(&s.physics),8);
 return move_hash(h,reinterpret_cast<const unsigned char*>(&s.bhop),32);
}
static inline __attribute__((always_inline)) void movement_transform(void* self,MoveTime time,unsigned char* command){
 auto& data=movement_data;auto& telemetry=data.telemetry;++telemetry.calls;if(!command)return;
 const u32 token=*reinterpret_cast<u32*>(command+0x10);telemetry.token=token;telemetry.dt=time.dt;
 MoveSettings s{};const u32 before=__atomic_load_n(&data.settings.sequence,__ATOMIC_ACQUIRE);volatile const u64* source=reinterpret_cast<volatile const u64*>(&data.settings);u64* target=reinterpret_cast<u64*>(&s);for(unsigned i=0;i<8;++i)target[i]=source[i];
 if(before!=__atomic_load_n(&data.settings.sequence,__ATOMIC_ACQUIRE)||(before&1)||!s.enabled||s.physics!=reinterpret_cast<u64>(self)||static_cast<int>(token-s.epoch)<0||static_cast<int>(s.deadline-token)<0||time.dt<=0||time.dt>.1f||!move_finite(time.dt))return;
 auto& cached=data.cache[token&255];float* move=reinterpret_cast<float*>(command+0x28);
 const float raw_x=move[0],raw_y=move[1];const float mag2=raw_x*raw_x+raw_y*raw_y;
 const float input_yaw=*reinterpret_cast<float*>(command+0x24);
 const u32 input_jump=command[0x31];
 auto* physics=static_cast<unsigned char*>(self);
 auto* tof=*reinterpret_cast<unsigned char**>(physics+0x20);
 if(!tof)return;
 const unsigned contact=tof[0x60];
 const u32 config=move_config(s);
 if(cached.valid&&cached.token==token&&cached.config==config&&cached.contact==contact&&
    cached.source_yaw==input_yaw&&cached.source_dt==time.dt&&
    ((raw_x==cached.source_x&&raw_y==cached.source_y&&input_jump==cached.source_jump)||
     (raw_x==cached.x&&raw_y==cached.y&&input_jump==cached.jump))){
  move[0]=cached.x;move[1]=cached.y;command[0x31]=cached.jump;return;
 }
 telemetry.raw_x=raw_x;telemetry.raw_y=raw_y;
 if(hook_generation::unpack_mode(s.mode)==2){
  float yaw=input_yaw,wx=s.pad[0],wz=s.pad[1];
  if(!move_finite(raw_x)||!move_finite(raw_y)||mag2>.04f||command[0x31]||!move_finite(yaw)||absf(yaw)>720||!move_finite(wx)||!move_finite(wz)||wx*wx+wz*wz>1.01f||*reinterpret_cast<u32*>(command+0x1c)!=1)return;
  if(contact!=1)return;
  while(yaw>180)yaw-=360;while(yaw<-180)yaw+=360;float a=yaw*.0174532925199433f,cs=cosine(a),sn=sine(a);move[0]=cs*wx-sn*wz;move[1]=sn*wx+cs*wz;
  telemetry.out_x=move[0];telemetry.out_y=move[1];cached={token,1,command[0x31],config,move[0],move[1],raw_x,raw_y,input_yaw,time.dt,input_jump,contact};return;
 }
 if(!move_finite(raw_x)||!move_finite(raw_y)||mag2>1.21f||mag2<.0144f||(!s.activation&&!command[0x31]))return;
 // self is the live hlu currently executing; these same owned fields are used by the original method.
 auto* parameters=*reinterpret_cast<unsigned char**>(physics+0x28);if(!parameters)return;
 const float vx=*reinterpret_cast<float*>(tof+0x1c),vz=*reinterpret_cast<float*>(tof+0x24);
 const unsigned previous=physics[0x30];
 if(!move_finite(vx)||!move_finite(vz)||absf(vx)>50||absf(vz)>50||
    !movement_ground::valid(contact,previous))return;
 const unsigned ground=movement_ground::grounded(contact)?1U:0U;
 const float speed=rootf(vx*vx+vz*vz);telemetry.token=token;telemetry.ground=ground;telemetry.speed=speed;if(speed>telemetry.peak)telemetry.peak=speed;telemetry.raw_x=raw_x;telemetry.raw_y=raw_y;telemetry.dt=time.dt;
 if(s.bhop&&ground&&speed>=s.min_speed){command[0x31]=1;++telemetry.jumps;}
 if(s.strafe&&s.strength>0&&!ground&&speed>.5f&&*reinterpret_cast<u32*>(command+0x1c)==1){
  float yaw=*reinterpret_cast<float*>(command+0x24);const float acceleration=*reinterpret_cast<float*>(parameters+0x4c),cap=*reinterpret_cast<float*>(parameters+0x50);
  if(move_finite(yaw)&&absf(yaw)<=720&&move_finite(acceleration)&&acceleration>=0&&acceleration<=1000&&move_finite(cap)&&cap>0&&cap<=30){
   while(yaw>180)yaw-=360;while(yaw<-180)yaw+=360;telemetry.yaw=yaw;const float radians=yaw*.0174532925199433f,cs=cosine(radians),sn=sine(radians);
   const float vnx=vx/speed,vnz=vz/speed;const float desired_x=cs*raw_x+sn*raw_y,desired_z=-sn*raw_x+cs*raw_y;
   const float cross=vnz*desired_x-vnx*desired_z;int side;
   if(hook_generation::unpack_mode(s.mode)==0&&absf(raw_x)>.2f)side=raw_x>0?1:-1;else if(absf(cross)>.013f)side=cross>0?1:-1;else side=token&1?1:-1;
   const float along=clampf((cap-acceleration*time.dt)/speed,0,1),across=rootf(1-along*along)*float(side);
   const float wx=vnx*along+vnz*across,wz=vnz*along-vnx*across;
   const float tx=cs*wx-sn*wz,ty=sn*wx+cs*wz,blend=clampf(s.strength,0,100)*.01f;
   float x=raw_x*(1-blend)+tx*blend,y=raw_y*(1-blend)+ty*blend,norm=rootf(x*x+y*y);if(norm>.001f){move[0]=x/norm;move[1]=y/norm;++telemetry.strafes;}
  }
 }
 telemetry.out_x=move[0];telemetry.out_y=move[1];
 cached={token,1,command[0x31],config,move[0],move[1],raw_x,raw_y,input_yaw,time.dt,input_jump,contact};
}
extern "C" __attribute__((section(".text.move"))) MoveVec movement_hook(void* self,MoveTime time,void* command,void* method){
 movement_transform(self,time,static_cast<unsigned char*>(command));using Original=MoveVec(*)(void*,MoveTime,void*,void*);return reinterpret_cast<Original>(movement_data.settings.original)(self,time,command,method);
}
