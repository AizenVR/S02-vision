
// ================================================================================
// @project     ImGui Source
// @bot         t.me/imguisource_bot
// @channel_1   t.me/ImGui_Source_FIXNEY (ImGui Source)
// @channel_2   t.me/il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <array>
#include "../other/memory.hpp"

namespace map_detection {
struct scene_snapshot {
    uint64_t manager=0,scene=0;
    uint32_t handle=0;
    std::string name;
    bool operator==(const scene_snapshot& s)const{return manager==s.manager&&scene==s.scene&&handle==s.handle&&name==s.name;}
};
inline std::string canonical(std::string name) {
    const auto slash=name.find_last_of("/\\");if(slash!=std::string::npos)name.erase(0,slash+1);
    for(char& c:name){if(c>='A'&&c<='Z')c=char(c-'A'+'a');}
    if(name.size()>6&&name.substr(name.size()-6)==".unity")name.resize(name.size()-6);
    if(name=="trainingoutside")name="training";
    return name;
}
inline int find(const std::string& scene,const char* const* names,int count) {
    const auto name=canonical(scene);for(int i=0;i<count;++i)if(name==names[i])return i;return -1;
}
template<class Read> bool read_scene(uint64_t base,Read read,scene_snapshot& result) {
    result={};auto pointer=[](uint64_t p){return p>=0x10000&&p<proc::kAddressLimit&&(p&7)==0;};
    if(!base)return false;
    // Matching XAPK: SceneManager getter 54E6ED0, active scene 54E8A8C,
    // name 559EB54, loaded state 559EB8C. No remote calls or writes.
    uint64_t mgr=0,scene=0;
    if(!read(base+0xd011808,&mgr,8)||!pointer(mgr)||!read(mgr+0x48,&scene,8))return false;
    if(!scene){uint64_t items=0,count=0;if(!read(mgr+0x50,&items,8)||!read(mgr+0x60,&count,8)||!pointer(items)||!count||count>64||!read(items+(count-1)*8,&scene,8))return false;}
    if(!pointer(scene))return false;
    uint32_t handle=0,state=0;unsigned char bytes[32]{},after[32]{};
    if(!read(scene+8,&handle,4)||!read(scene+0x9c,&state,4)||state!=2||!handle||!read(scene+0x38,bytes,32)||bytes[31]>=0x40)return false;
    size_t length=0;while(length<31&&bytes[length]){if(bytes[length]<32||bytes[length]>126)return false;++length;}
    if(!length||length==31)return false;
    uint64_t mgr_after=0,scene_after=0;uint32_t state_after=0,handle_after=0;
    if(!read(base+0xd011808,&mgr_after,8)||mgr_after!=mgr||!read(mgr+0x48,&scene_after,8)||
       (scene_after&&scene_after!=scene)||!read(scene+0x9c,&state_after,4)||state_after!=state||
       !read(scene+8,&handle_after,4)||handle_after!=handle||!read(scene+0x38,after,32)||std::memcmp(bytes,after,32)!=0)return false;
    result={mgr,scene,handle,std::string(reinterpret_cast<char*>(bytes),length)};return true;
}
template<class Read,class Known> bool read_map_scene(uint64_t base,Read read,Known known,scene_snapshot& result) {
    if(!read_scene(base,read,result))return false;
    if(known(result.name))return true;
    // GetSceneAt native 559EE18 uses manager +8 (items), +18 (int count).
    // Additively loaded maps can leave Main as the active scene.
    uint64_t items=0;int32_t count=0;const auto manager=result.manager;
    if(!read(manager+8,&items,8)||!read(manager+0x18,&count,4)||items<0x10000||count<1||count>64)return true;
    std::array<uint64_t,64> scenes{},after{};
    if(!read(items,scenes.data(),size_t(count)*8))return true;
    scene_snapshot candidate;int matches=0;
    for(int i=0;i<count;++i){
        const uint64_t scene=scenes[i];if(scene<0x10000||scene>=proc::kAddressLimit||(scene&7))continue;
        uint32_t handle=0,state=0;unsigned char name[32]{},check[32]{};
        if(!read(scene+8,&handle,4)||!handle||!read(scene+0x9c,&state,4)||state!=2||!read(scene+0x38,name,32)||name[31]>=0x40)continue;
        size_t n=0;while(n<31&&name[n]>=32&&name[n]<=126)++n;if(!n||n==31||name[n]!=0)continue;
        const std::string text(reinterpret_cast<char*>(name),n);if(!known(text))continue;
        uint32_t handle_after=0,state_after=0;
        if(!read(scene+8,&handle_after,4)||handle_after!=handle||!read(scene+0x9c,&state_after,4)||state_after!=2||!read(scene+0x38,check,32)||std::memcmp(name,check,32))continue;
        candidate={manager,scene,handle,text};++matches;
    }
    uint64_t manager_after=0,items_after=0;int32_t count_after=0;
    if(matches!=1||!read(base+0xd011808,&manager_after,8)||manager_after!=manager||!read(manager+8,&items_after,8)||items_after!=items||
       !read(manager+0x18,&count_after,4)||count_after!=count||!read(items,after.data(),size_t(count)*8)||std::memcmp(scenes.data(),after.data(),size_t(count)*8))return true;
    result=candidate;return true;
}
struct detector {
    scene_snapshot pending,current;int stable=0;bool ready=false;
    bool observe(const scene_snapshot& sample,bool valid) {
        const bool had=ready;const auto old=current;
        if(!valid){pending=current={};stable=0;ready=false;return had;}
        if(!(sample==pending)){pending=sample;stable=1;ready=false;current={};}
        else if(stable<2)++stable;
        if(stable>=2){current=sample;ready=true;}
        return had!=ready||!(old==current);
    }
    void reset(){pending=current={};stable=0;ready=false;}
};
inline detector live;
inline std::string status="Waiting for scene";
}
