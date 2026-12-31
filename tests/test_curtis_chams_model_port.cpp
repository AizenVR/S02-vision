#include "../src/curtis/chams_model.hpp"
#include <cassert>
#include <cstring>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
struct Fake {
    std::unordered_map<uint64_t, uint8_t> mem;
    std::unordered_map<uint64_t, std::string> klass;
    template<typename T> void put(uint64_t a,T v){const auto* p=(uint8_t*)&v;for(size_t i=0;i<sizeof(v);i++)mem[a+i]=p[i];}
    bool read(uint64_t a,void* output,size_t bytes){auto* p=(uint8_t*)output;for(size_t i=0;i<bytes;i++){auto it=mem.find(a+i);if(it==mem.end())return false;p[i]=it->second;}return true;}
    bool named(uint64_t p,const char* s){return klass[p]==s;}
};
int main(){
    Fake f;
    constexpr uint64_t player=0x100000,parts=0x110000,list=0x120000,array=0x130000,
        model=0x140000,bindings=0x150000,renderer=0x160000;
    f.klass[player]="ake";f.klass[model]="bis";f.klass[bindings]="CharacterBindings";f.klass[renderer]="SkinnedMeshRenderer";
    f.put(player+0x28,parts);f.put(parts+0x10,list);f.put(list+0x10,array);f.put(list+0x18,uint32_t(1));
    f.put(array+0x18,uint64_t(1));f.put(array+0x20,model);f.put(model+0x30,bindings);f.put(bindings+0x38,renderer);
    chams_model::Result result{};const char* stage="";
    assert(chams_model::resolve(f,player,result,stage)&&result.renderer==renderer);
    f.put(array+0x20,uint64_t(0)); assert(!chams_model::resolve(f,player,result,stage));
    f.put(array+0x20,model);f.put(list+0x18,uint32_t(80));assert(!chams_model::resolve(f,player,result,stage));
}
