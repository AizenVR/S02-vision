
// ================================================================================
// Community links:
// - @imguisource_bot
// - @ImGui_Source_FIXNEY (ImGui Source)
// - @il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// Read-only lookup through the 1.1.0 player parts list, also used by the
// existing skeleton reader. The model is not required to be in cpa components.
namespace chams_model {
struct Result { uint64_t model{},bindings{},renderer{}; };
inline bool pointer(uint64_t value) {
    return value>=0x100000 && value<=0x0000fffffffffff8ULL && !(value&7);
}
template<class Reader>
bool resolve(Reader& read,uint64_t player,Result& output,const char*& stage) {
    output={};
    auto value=[&](uint64_t address,auto& result) {
        result=0;return read.read(address,&result,sizeof(result));
    };
    stage="Player object type unavailable";
    if(!pointer(player)||!read.named(player,"ake"))return false;
    uint64_t parts=0,list=0,array=0,capacity=0;int count=0;
    stage="Player model parts unavailable";
    if(!value(player+0x28,parts)||!pointer(parts)||
       !value(parts+0x10,list)||!pointer(list)||
       !value(list+0x10,array)||!pointer(array))return false;
    stage="Player model parts invalid";
    if(!value(list+0x18,count)||count<=0||count>64||
       !value(array+0x18,capacity)||capacity<uint64_t(count)||capacity>256)return false;
    std::array<uint64_t,64> entries{};
    if(!read.read(array+0x20,entries.data(),std::size_t(count)*sizeof(uint64_t)))return false;
    Result candidate;uint64_t model_slot=0,bindings_slot=0;
    stage="Player model component unavailable";
    for(std::size_t i=0;i<std::size_t(count);++i)if(pointer(entries[i])&&read.named(entries[i],"bis")) {
        candidate.model=entries[i];model_slot=array+0x20+i*8;break;
    }
    if(!candidate.model)return false;
    stage="Player CharacterBindings unavailable";
    // Prefer the measured slot; a class check permits the same bounded field
    // reordering as the skeleton reader without accepting an arbitrary pointer.
    constexpr uint64_t fields[]={0x30,0x20,0x28,0x38};
    for(uint64_t field:fields) {
        uint64_t object=0;
        if(value(candidate.model+field,object)&&pointer(object)&&read.named(object,"CharacterBindings")) {
            candidate.bindings=object;bindings_slot=candidate.model+field;break;
        }
    }
    if(!candidate.bindings)return false;
    stage="Player body renderer unavailable";
    // Only the body slot: do not accidentally select gloves or another mesh.
    if(!value(candidate.bindings+0x38,candidate.renderer)||!pointer(candidate.renderer)||
       !read.named(candidate.renderer,"SkinnedMeshRenderer"))return false;
    stage="Player model changed during lookup";
    uint64_t check=0; int count_check=0;
    if(!value(player+0x28,check)||check!=parts||
       !value(parts+0x10,check)||check!=list||
       !value(list+0x10,check)||check!=array||
       !value(list+0x18,count_check)||count_check!=count||
       !value(array+0x18,check)||check!=capacity||
       !value(model_slot,check)||check!=candidate.model||
       !value(bindings_slot,check)||check!=candidate.bindings||
       !value(candidate.bindings+0x38,check)||check!=candidate.renderer||
       !read.named(player,"ake")||!read.named(candidate.model,"bis")||
       !read.named(candidate.bindings,"CharacterBindings")||
       !read.named(candidate.renderer,"SkinnedMeshRenderer"))return false;
    output=candidate;stage="Model resolved";return true;
}
} // namespace chams_model
