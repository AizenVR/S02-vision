#include "../src/func/curtis_shot_core.hpp"
#include "../src/game/local_command_snapshot.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>

int main() {
    using namespace vision_shot_pair;
    Snapshot shot{};
    shot.pid=42;shot.base=0x100000000;shot.epoch=1;
    shot.command=0x200000000;shot.generator=shot.base+0x9CB0A44;
    shot.token=17;shot.sampled_ms=100;
    shot.original={{0,0,0},{0,0,1}};
    shot.source_rotation={0,0,0,1};
    const Pair horizontal=plan(shot,{10,0,10});
    assert(horizontal.valid);
    assert(std::fabs(horizontal.look.yaw-45.f)<.05f);
    assert(std::fabs(horizontal.look.pitch)<.05f);
    assert(std::fabs(horizontal.ray.direction.x-.7071068f)<.005f);
    const Pair vertical=plan(shot,{0,10,10});
    assert(vertical.valid);
    assert(vertical.ray.direction.y>0.6f);
    assert(std::fabs(vertical.look.pitch)>40.f);
    assert(!plan(shot,{0,0,0}).valid);
    shot.source_rotation={0,0,0,0};
    assert(!plan(shot,{10,0,10}).valid);

    // Exercise the same acquisition contract as the runtime, including the
    // published command token and the post-read generation check.
    std::array<unsigned char,512> ram{};
    constexpr uint64_t local=0x100000000,world=local+0x80;
    constexpr uint64_t store=local+0x100,command=local+0x180;
    const auto put=[&](uint64_t a,const auto& value) {
        std::memcpy(ram.data()+(a-local),&value,sizeof(value));
    };
    const uint8_t owner=1;
    const uint32_t token=77;
    put(local+0x44,owner);
    put(local+0x18,world);
    put(world+0x28,store);
    put(store+0x10,command);
    put(command+0x10,token);
    auto read=[&](uint64_t a,void* p,size_t n) {
        if (a<local || a+n>local+ram.size()) return false;
        std::memcpy(p,ram.data()+(a-local),n);return true;
    };
    auto ptr=[](uint64_t p){return p>=0x100000000;};
    auto type=[&](uint64_t a,const char* name){
        return (a==world && std::strcmp(name,"ggk")==0) ||
               (a==store && std::strcmp(name,"lyp")==0) ||
               (a==command && std::strcmp(name,"ubz")==0);
    };
    local_command_snapshot::Snapshot result{};
    assert(local_command_snapshot::acquire_stable(local,0x44,0x18,read,ptr,type,result)==
           local_command_snapshot::Status::Valid);
    assert(result.command==command && result.token==token);
    const uint8_t not_local=0;
    put(local+0x44,not_local);
    assert(local_command_snapshot::acquire_stable(local,0x44,0x18,read,ptr,type,result)==
           local_command_snapshot::Status::NotLocal);
    return 0;
}
