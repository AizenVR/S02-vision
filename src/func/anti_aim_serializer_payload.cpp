
// ================================================================================
// Get latest sources from @imguisource_bot
// Join ImGui Source: t.me/ImGui_Source_FIXNEY
// Join shit src 🧨: t.me/il2cpp_src
// ================================================================================

// Payload runs only while Unity serializes an outgoing command. Original
// command objects and prediction state remain untouched.
#include "anti_aim_token_gate.hpp"
using u32=unsigned; using u64=unsigned long long;
struct Command {u64 words[10];};
struct Look {u32 has;float pitch,yaw;};
struct Settings {u32 sequence,enabled,epoch,deadline;u32 yaw_mode,pitch_mode;float offset,jitter,speed,step,jitter_hz;u32 reserved;u64 write,compress;};
struct Entry {u32 token,valid;Look look;float move_x,move_y;u32 signature;};
struct Quat {float x,y,z,w;};
struct Preview {u64 owner;u32 sequence,enabled;Quat body,look;u64 body_hits,look_hits;float vertical;u32 pad;u64 pitch_hits;};
struct ZeroTelemetry {u64 received,changed,exhausted;anti_aim_token_gate::State gate;};
struct Data {Settings settings;u64 writes,compresses,changed;u32 last_token,last_has;float input_pitch,input_yaw,sent_pitch,sent_yaw;u32 null_command,no_look,rejected_settings,attack_command;Entry cache[256];Preview preview;ZeroTelemetry zero;};
extern "C" Data payload_data;
__asm__(".pushsection .payload_data,\"aw\"\n.balign 16\n.global payload_data\npayload_data:\n.zero 8432\n.popsection\n");
static inline __attribute__((always_inline)) float wrap(float v){while(v>180.f)v-=360.f;while(v<-180.f)v+=360.f;return v;}
static inline __attribute__((always_inline)) float sine(float x){const float z=x*x;return x*(1.f+z*(-1.f/6.f+z*(1.f/120.f+z*(-1.f/5040.f+z*(1.f/362880.f+z*(-1.f/39916800.f+z/6227020800.f))))));}
static inline __attribute__((always_inline)) float cosine(float x){const float z=x*x;return 1.f+z*(-.5f+z*(1.f/24.f+z*(-1.f/720.f+z*(1.f/40320.f+z*(-1.f/3628800.f+z*(1.f/479001600.f-z/87178291200.f))))));}
static inline __attribute__((always_inline)) u32 hash_bytes(u32 seed, const unsigned char* bytes, unsigned count){
 for(unsigned i=0;i<count;++i){seed^=bytes[i];seed*=16777619u;}
 return seed;
}
static inline __attribute__((always_inline)) u32 command_signature(const unsigned char* bytes, const Settings& s){
 u32 hash=hash_bytes(2166136261u,bytes+0x10,4);
 hash=hash_bytes(hash,bytes+0x1c,20);
 hash=hash_bytes(hash,reinterpret_cast<const unsigned char*>(&s.epoch),4);
 hash=hash_bytes(hash,reinterpret_cast<const unsigned char*>(&s.reserved),4);
 return hash==0xffffffffu?0xfffffffeu:hash;
}
static inline __attribute__((always_inline)) void transform(Command& copy,const Command* original){
 volatile const u64* input=original->words;for(unsigned i=0;i<10;++i)copy.words[i]=input[i];
 auto* bytes=reinterpret_cast<unsigned char*>(&copy);
 const u32 packet_token=*reinterpret_cast<u32*>(bytes+0x10);
 auto* look=reinterpret_cast<Look*>(bytes+0x1c);
 auto* move=reinterpret_cast<float*>(bytes+0x28);
 auto& d=payload_data;d.last_token=packet_token;d.last_has=look->has;
 if(packet_token==0)++d.zero.received;
 Settings s;const u32 a=__atomic_load_n(&d.settings.sequence,__ATOMIC_ACQUIRE);
 volatile const u64* settings=reinterpret_cast<volatile const u64*>(&d.settings);
 auto* target=reinterpret_cast<u64*>(&s);
 for(unsigned i=0;i<sizeof(Settings)/8;++i)target[i]=settings[i];
 const u32 b=__atomic_load_n(&d.settings.sequence,__ATOMIC_ACQUIRE);
 const bool stable=a==b&&!(a&1);
 u32 token=packet_token;
 anti_aim_token_gate::Result admission=anti_aim_token_gate::Result::InvalidWindow;
 if(stable&&s.enabled)
  admission=anti_aim_token_gate::resolve(packet_token,s.epoch,s.deadline,d.zero.gate,token);
 if(packet_token==0&&admission==anti_aim_token_gate::Result::Exhausted)++d.zero.exhausted;
 const bool allowed=stable&&s.enabled&&admission==anti_aim_token_gate::Result::Accepted;
 auto& entry=d.cache[token&255];
 // An attack always preserves the original angles and pins the *effective*
 // local sequence, even when the serialized object has token zero.
 if(bytes[0x32]||bytes[0x33]){
  ++d.attack_command;
  if(allowed){entry.look=*look;entry.move_x=move[0];entry.move_y=move[1];
   entry.token=token;entry.signature=0xffffffffu;entry.valid=1;}
  return;
 }
 const u32 signature=allowed?command_signature(bytes,s):0;
 if(allowed&&entry.valid&&entry.token==token&&
    (entry.signature==0xffffffffu||entry.signature==signature)){
  *look=entry.look;move[0]=entry.move_x;move[1]=entry.move_y;return;
 }
 bool applied=false;
 if(allowed&&look->has==1&&look->pitch>=-90.f&&look->pitch<=90.f&&
    look->yaw>=-360.f&&look->yaw<=360.f){
  float yaw=look->yaw+(s.yaw_mode==3?0.f:s.offset);
  const u32 elapsed=token-s.epoch;
  const float jitter_hz=s.jitter_hz>=1.f&&s.jitter_hz<=40.f?s.jitter_hz:8.f;
  if(s.yaw_mode==1)yaw+=((u32(float(elapsed)*s.step*jitter_hz)&1)?s.jitter:-s.jitter);
  const float seconds=float(elapsed)*s.step;
  const u32 phase_tick=u32(seconds*8.f);
  if(s.yaw_mode==2||s.yaw_mode==7){float phase=seconds*s.speed;phase-=float(u32(phase/360.f))*360.f;if(s.yaw_mode==7)phase=float(u32(phase/45.f))*45.f;yaw+=phase;}
  if(s.yaw_mode==4){float cycle=seconds-float(u32(seconds));float triangle=cycle<.5f?cycle*4.f-1.f:3.f-cycle*4.f;yaw+=triangle*s.jitter;}
  if(s.yaw_mode==5){u32 random=phase_tick+0x9e3779b9u;random^=random>>16;random*=0x7feb352du;random^=random>>15;random*=0x846ca68bu;random^=random>>16;yaw+=(float(random&0xffffu)/32767.5f-1.f)*s.jitter;}
  if(s.yaw_mode==6)yaw+=(float(phase_tick%3)-1.f)*s.jitter;
  d.input_pitch=look->pitch;d.input_yaw=look->yaw;
  const float delta=wrap(look->yaw-yaw)*.017453292519943295f;
  const float cs=cosine(delta),sn=sine(delta);const float mx=move[0],my=move[1];
  if((mx!=0.f||my!=0.f)&&mx>=-1.001f&&mx<=1.001f&&my>=-1.001f&&my<=1.001f){move[0]=cs*mx+sn*my;move[1]=-sn*mx+cs*my;}
  if(s.pitch_mode==1)look->pitch=-89.f;
  else if(s.pitch_mode==2)look->pitch=89.f;
  else if(s.pitch_mode==3)look->pitch=0.f;
  else if(s.pitch_mode==4)look->pitch=(phase_tick&1)?89.f:-89.f;
  else if(s.pitch_mode==5){float cycle=seconds*.5f;cycle-=float(u32(cycle));look->pitch=sine((cycle*2.f-1.f)*3.14159265358979323846f)*60.f;}
  look->yaw=wrap(yaw);
  d.last_token=packet_token;d.last_has=look->has;d.sent_pitch=look->pitch;d.sent_yaw=look->yaw;
  ++d.changed;if(packet_token==0)++d.zero.changed;applied=true;
 }else if(look->has!=1){++d.no_look;}else{++d.rejected_settings;}
 if(applied){entry.look=*look;entry.move_x=move[0];entry.move_y=move[1];entry.token=token;entry.signature=signature;entry.valid=1;}
}
extern "C" __attribute__((section(".text.write"))) void payload_write(void* self,void* stream,void* resolver,const Command* command,void* method){
 ++payload_data.writes;
 using Fn=void(*)(void*,void*,void*,const Command*,void*);
 if(!command){++payload_data.null_command;reinterpret_cast<Fn>(payload_data.settings.write)(self,stream,resolver,command,method);return;}
 Command copy;transform(copy,command);reinterpret_cast<Fn>(payload_data.settings.write)(self,stream,resolver,&copy,method);
}
extern "C" __attribute__((section(".text.compress"))) void payload_compress(void* self,void* stream,void* resolver,void* compressor,const Command* current,const Command* previous,void* method){
 ++payload_data.compresses;
 using Fn=void(*)(void*,void*,void*,void*,const Command*,const Command*,void*);
 if(!current||!previous){++payload_data.null_command;reinterpret_cast<Fn>(payload_data.settings.compress)(self,stream,resolver,compressor,current,previous,method);return;}
 Command a,b;transform(b,previous);transform(a,current);reinterpret_cast<Fn>(payload_data.settings.compress)(self,stream,resolver,compressor,&a,&b,method);
}
static_assert(sizeof(Command)==0x50);
static_assert(sizeof(Settings)==64);
static_assert(sizeof(Entry)==32);
static_assert(__builtin_offsetof(Data, cache)==0x80);
static_assert(sizeof(ZeroTelemetry)==32);
static_assert(__builtin_offsetof(Data, zero)==8400);
static_assert(sizeof(Data)==8432);


extern "C" __attribute__((section(".text.preview_body"))) Quat payload_preview_body(void* self,void*){
 auto& d=payload_data;auto& p=d.preview;const u32 a=__atomic_load_n(&p.sequence,__ATOMIC_ACQUIRE);
 if(!(a&1)&&p.enabled&&d.settings.enabled&&static_cast<int>(d.settings.deadline-d.last_token)>=0&&p.owner==reinterpret_cast<u64>(self)){Quat q=p.body;const u32 b=__atomic_load_n(&p.sequence,__ATOMIC_ACQUIRE);if(a==b){++p.body_hits;return q;}}
 return *reinterpret_cast<const Quat*>(reinterpret_cast<const char*>(self)+0x30);
}
extern "C" __attribute__((section(".text.preview_look"))) Quat payload_preview_look(void* self,void*){
 auto& d=payload_data;auto& p=d.preview;const u32 a=__atomic_load_n(&p.sequence,__ATOMIC_ACQUIRE);
 if(!(a&1)&&p.enabled&&d.settings.enabled&&static_cast<int>(d.settings.deadline-d.last_token)>=0&&p.owner==reinterpret_cast<u64>(self)){Quat q=p.look;const u32 b=__atomic_load_n(&p.sequence,__ATOMIC_ACQUIRE);if(a==b){++p.look_hits;return q;}}
 return *reinterpret_cast<const Quat*>(reinterpret_cast<const char*>(self)+0x68);
}

extern "C" __attribute__((section(".text.preview_pitch"))) float payload_preview_pitch(void* self,void*){
 auto& d=payload_data;auto& p=d.preview;const u32 a=__atomic_load_n(&p.sequence,__ATOMIC_ACQUIRE);
 if(!(a&1)&&p.enabled&&d.settings.enabled&&static_cast<int>(d.settings.deadline-d.last_token)>=0&&p.owner==reinterpret_cast<u64>(self)){float value=p.vertical;const u32 b=__atomic_load_n(&p.sequence,__ATOMIC_ACQUIRE);if(a==b){++p.pitch_hits;return value;}}
 return *reinterpret_cast<const float*>(reinterpret_cast<const char*>(self)+0xa8);
}
