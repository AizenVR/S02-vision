#pragma once
#include "rig_snapshot.hpp"
#include "../game/player.hpp"
#include <array>
#include <cstring>
#include <unordered_map>
#include <string_view>
#include <algorithm>

namespace live_rig_reader {
// dump.cs establishes field order and types, not instantiated generic offsets.
// Candidate ARM64 layouts below are accepted only after live structural checks.
constexpr uint64_t kEntries=skeleton110::kEntries, kCount=skeleton110::kCount;
constexpr uint64_t kWrapperDict=0x10, kWrapperKeys=0x18, kWrapperValues=0x20;
constexpr uint64_t kBuckets=0x10, kFreeCount=0x28, kVersion=0x2c;
constexpr int kMaxEntries=128;
struct Entry { int32_t hash, next, key, pad; uint64_t value; };
static_assert(sizeof(Entry)==skeleton110::kEntryStride && offsetof(Entry,key)==skeleton110::kEntryKey && offsetof(Entry,value)==skeleton110::kEntryValue);
using Engine=memv2::Engine;
inline bool ptr(uint64_t v) { return obj_ptr(v) && !(v&7); }
inline bool native_ptr(uint64_t v, uint64_t alignment=8) {
    return plausible(v) && !(v & (alignment-1));
}
inline bool same_class(Engine& e,uint64_t obj,uint64_t expected) {
    uint64_t klass{};
    return ptr(obj) && ptr(expected) && e.read_value(obj,klass) && klass==expected;
}
inline uint64_t type(Engine& e,uint64_t base,uint64_t offset) {
    uint64_t v{}; return e.read_value(base+offset,v) && typeinfo_guard::resolved_class(v) ? v : 0;
}
// Strict transform decoding: failed parent reads must never become index 0.
struct Node { player::TransformEntry tr{}; int parent=-2; };
// Adjacent fields are fetched in one backend call; nonadjacent layouts
// retain the original two verified reads.
template<class A,class B>
inline bool read_pair(Engine& e,uint64_t base,int oa,A& a,int ob,B& b) {
    if(oa<0 || ob<0) return false;
    const int lo=std::min(oa,ob);
    const size_t hi=std::max(size_t(oa)+sizeof(A),size_t(ob)+sizeof(B));
    std::array<unsigned char,32> bytes{};
    if(hi-size_t(lo)<=bytes.size() && e.read(base+lo,bytes.data(),hi-size_t(lo))) {
        std::memcpy(&a,bytes.data()+oa-lo,sizeof(A));
        std::memcpy(&b,bytes.data()+ob-lo,sizeof(B));
        return true;
    }
    return e.read_value(base+oa,a) && e.read_value(base+ob,b);
}
struct TransformDecoder {
    Engine& e;
    player::TransformLayout layout;
    struct Table { uint64_t entries{}, parents{}; std::unordered_map<int,Node> nodes; };
    std::unordered_map<uint64_t, Table> tables;
    bool world(uint64_t native, Vector3& out) {
        if (!native_ptr(native) || layout.data_offset<0 || layout.index_offset<0 ||
            layout.entries_offset<0 || layout.parents_offset<0) return false;
        uint64_t data{},entries{},parents{}; int idx=-1;
        if (!read_pair(e,native,layout.data_offset,data,layout.index_offset,idx) ||
            !native_ptr(data) || idx<0 || idx>8192) return false;
        auto it_table=tables.find(data);
        if(it_table==tables.end()) {
            if(!read_pair(e,data,layout.entries_offset,entries,layout.parents_offset,parents) ||
               !native_ptr(entries,4) || !native_ptr(parents,4) || entries==parents) return false;
            it_table=tables.emplace(data,Table{entries,parents,{}}).first;
        }
        auto& table=it_table->second;
        entries=table.entries; parents=table.parents;
        auto& cache=table.nodes;
        std::array<int,128> visited{}; int depth=0;
        Vector3 pos{};
        while (idx>=0) {
            if (idx>8192 || depth>=int(visited.size())) return false;
            for(int i=0;i<depth;++i) if(visited[i]==idx) return false;
            auto it=cache.find(idx);
            if(it==cache.end()) {
                Node n;
                if(!e.read_value(entries+uint64_t(idx)*sizeof(n.tr),n.tr) || !player::entry_valid(n.tr) ||
                   !e.read_value(parents+uint64_t(idx)*sizeof(int),n.parent) || n.parent< -1 || n.parent>8192) return false;
                it=cache.emplace(idx,n).first;
            }
            const auto& t=it->second.tr;
            const Vector3 p(t.position.x,t.position.y,t.position.z);
            if (!depth) pos=p;
            else {
                // Apply ancestor rotation as a unit quaternion, as in the
                // general Transform readers. A scaled q silently distorts
                // the bone's world position when passed to rotate().
                Vector4 ancestor_rotation = t.rotation;
                if (!player::normalize_quaternion(ancestor_rotation)) return false;
                pos=player::rotate(ancestor_rotation,
                    Vector3(pos.x*t.scale.x,pos.y*t.scale.y,pos.z*t.scale.z))+p;
            }
            visited[depth++]=idx;
            idx=it->second.parent;
        }
        if (!depth || !player::plausible_world_position(pos)) return false;
        out=pos; return true;
    }
};
// Read the object's actual class identity even when a TypeInfo slot is still
// a lazy token. No global metadata-name cache is shared with the render thread.
inline bool named_class(Engine& e, uint64_t obj, uint64_t expected,
                        std::string_view label) {
    uint64_t klass{}, name{};
    if (!ptr(obj) || !e.read_value(obj,klass) || !ptr(klass)) return false;
    if (expected && klass==expected) return true;
    if (!e.read_value(klass+astra::offsets::class_layout::kName,name) || !obj_ptr(name)) return false;
    // Class strings are byte-aligned, not necessarily pointer-aligned.
    char text[64]{};
    if (!e.read(name,text,sizeof(text))) return false;
    const auto* end=static_cast<const char*>(std::memchr(text,0,sizeof(text)));
    return end && std::string_view(text,size_t(end-text))==label;
}
inline uint64_t model_part(Engine& e,uint64_t actor,uint64_t expected) {
    uint64_t container{},list{},array{},length{}; int count{};
    if(!e.read_value(actor+v100::player_parts,container) || !ptr(container) ||
       !e.read_value(container+v100::parts_list,list) || !ptr(list) ||
       !e.read_value(list+v100::list_count,count) || count<=0 || count>64 ||
       !e.read_value(list+v100::list_items,array) || !ptr(array) ||
       !e.read_value(array+v100::array_length,length) || length<uint64_t(count) || length>256) return 0;
    std::array<uint64_t,64> parts{};
    if(!e.read(array+v100::array_data,parts.data(),size_t(count)*sizeof(uint64_t))) return 0;
    uint64_t found{};
    for(int i=0;i<count;++i) if(named_class(e,parts[i],expected,"bis")) {
        if(found && found!=parts[i]) return 0;
        found=parts[i];
    }
    return found;
}
using BoneRefs=std::array<uint64_t,rig_snapshot::kBoneCount>;
inline bool array_size(Engine& e,uint64_t a,uint64_t& len) {
    return ptr(a) && e.read_value(a+skeleton110::kArrayLength,len) && len>0 && len<=kMaxEntries;
}
inline bool has_core(const BoneRefs& refs) {
    int central=0, total=0;
    for(int i=0;i<int(refs.size());++i) if(refs[i] && rig_snapshot::wanted(i)) {
        ++total; if(rig_snapshot::central(i)) ++central;
    }
    return central>=2 && total>=5;
}
inline bool read_dict(Engine& e,uint64_t wrapper,BoneRefs& refs) {
    uint64_t dict{},entries{},buckets{},length{},bucket_len{};
    int count{},free_count{},version{};
    if(!e.read_value(wrapper+kWrapperDict,dict) || !ptr(dict) ||
       !(named_class(e,dict,0,"Dictionary`2") || named_class(e,dict,0,"Dictionary")) ||
       !e.read_value(dict+kEntries,entries) || !array_size(e,entries,length) ||
       !e.read_value(dict+kBuckets,buckets) || !array_size(e,buckets,bucket_len) || bucket_len!=length ||
       !e.read_value(dict+kCount,count) || count<=0 || uint64_t(count)>length ||
       !e.read_value(dict+kFreeCount,free_count) || free_count<0 || free_count>=count ||
       !e.read_value(dict+kVersion,version)) return false;
    std::array<Entry,kMaxEntries> items{};
    if(!e.read(entries+skeleton110::kArrayData,items.data(),size_t(count)*sizeof(Entry))) return false;
    BoneRefs candidate{}; std::array<bool,rig_snapshot::kBoneCount> seen{}; int active=0;
    for(int i=0;i<count;++i) {
        const auto& x=items[i];
        if(x.hash<0) continue;
        if(x.key<0 || x.key>=int(seen.size()) || seen[x.key] || x.hash!=x.key ||
           x.next< -1 || x.next>=count || x.next==i || (x.value && !ptr(x.value))) return false;
        seen[x.key]=true; candidate[x.key]=x.value; ++active;
    }
    int version_after{},count_after{}; uint64_t dict_after{},entries_after{};
    if(active!=count-free_count || !has_core(candidate) ||
       !e.read_value(dict+kVersion,version_after) || version_after!=version ||
       !e.read_value(dict+kCount,count_after) || count_after!=count ||
       !e.read_value(dict+kEntries,entries_after) || entries_after!=entries ||
       !e.read_value(wrapper+kWrapperDict,dict_after) || dict_after!=dict) return false;
    refs=candidate; return true;
}
inline bool read_serialized(Engine& e,uint64_t wrapper,BoneRefs& refs) {
    // These are the serialization fields declared in dump.cs. They can be
    // null after deserialization; no synthetic substitute is generated.
    uint64_t keys{},values{},n{},m{};
    if(!e.read_value(wrapper+kWrapperKeys,keys) || !array_size(e,keys,n) ||
       !e.read_value(wrapper+kWrapperValues,values) || !array_size(e,values,m) || n!=m || n>refs.size() ||
       !named_class(e,keys,0,"HumanBodyBones[]") || !named_class(e,values,0,"Transform[]")) return false;
    std::array<int32_t,rig_snapshot::kBoneCount> ids{};
    BoneRefs values_buf{},candidate{};
    if(!e.read(keys+skeleton110::kArrayData,ids.data(),size_t(n)*sizeof(int32_t)) ||
       !e.read(values+skeleton110::kArrayData,values_buf.data(),size_t(n)*sizeof(uint64_t))) return false;
    std::array<bool,rig_snapshot::kBoneCount> seen{};
    for(size_t i=0;i<n;++i) {
        const int key=ids[i]; const auto value=values_buf[i];
        if(key<0 || key>=int(seen.size()) || seen[key] || (value && !ptr(value))) return false;
        seen[key]=true; candidate[key]=value;
    }
    uint64_t ka{},va{};
    if(!has_core(candidate) || !e.read_value(wrapper+kWrapperKeys,ka) || ka!=keys ||
       !e.read_value(wrapper+kWrapperValues,va) || va!=values) return false;
    refs=candidate; return true;
}
struct AcquisitionStats { int refs{}, native{}, decoded{}, nearby{}, links{}, layouts{}, connected{}, central{}; };
inline bool layout_equal(const player::TransformLayout& a,const player::TransformLayout& b) {
    return a.data_offset==b.data_offset && a.index_offset==b.index_offset &&
           a.entries_offset==b.entries_offset && a.parents_offset==b.parents_offset;
}
inline bool layout_ok(const player::TransformLayout& l,int pid) {
    return l.pid==pid && l.data_offset>=0 && l.index_offset>=0 &&
           l.entries_offset>=0 && l.parents_offset>=0 && l.entries_offset!=l.parents_offset;
}
inline bool evaluate_pose(Engine& e,const BoneRefs& native,const Vector3& root,
                          const player::TransformLayout& layout,rig_snapshot::Pose& out,
                          AcquisitionStats& stats) {
    if(!layout_ok(layout,e.pid())) return false;
    ++stats.layouts;
    TransformDecoder decoder{e,layout,{}};
    rig_snapshot::Pose candidate{}; candidate.sampled_ms=diag::now_ms(); int decoded=0,nearby=0;
    auto point=[&](int i) {
        Vector3 pos{};
        if(!native[i] || !decoder.world(native[i],pos)) return;
        ++decoded;
        const auto d=pos-root;
        const float dist2=d.x*d.x+d.y*d.y+d.z*d.z;
        if(!std::isfinite(dist2) || dist2>12.25f) return;
        ++nearby; candidate.points[i]=pos; candidate.valid[i]=true;
    };
    // Decode each real joint independently, then retain a connected component.
    // Missing head/hips or an optional chest joint must not reject good limbs.
    int central_decoded=0;
    for(int i:rig_snapshot::central_bones) if(native[i]) {
        point(i); if(candidate.valid[i]) ++central_decoded;
    }
    if(central_decoded<2) {
        stats.decoded=std::max(stats.decoded,decoded);
        stats.nearby=std::max(stats.nearby,nearby);
        return false;
    }
    for(int i=0;i<int(native.size());++i) if(native[i] && !rig_snapshot::central(i)) point(i);
    const auto coverage=rig_snapshot::retain_connected(candidate);
    stats.decoded=std::max(stats.decoded,decoded);
    stats.nearby=std::max(stats.nearby,nearby);
    stats.links=std::max(stats.links,coverage.links);
    stats.connected=std::max(stats.connected,coverage.points);
    stats.central=std::max(stats.central,coverage.central);
    if(!rig_snapshot::drawable(coverage)) return false;
    out=candidate; return true;
}
struct LayoutCache { uint64_t epoch{}; int pid{-1}; player::TransformLayout valid{}; long long next_probe_ms{}; };
inline bool decode_pose(Engine& e,const BoneRefs& native,const Vector3& root,
                        player::TransformLayout roster,rig_snapshot::Pose& out,AcquisitionStats& stats,
                        player::TransformLayout& chosen) {
    // Worker-local cache. A layout confirmed on a root is not evidence that
    // the same native offsets decode the animated bones correctly.
    static thread_local LayoutCache cache;
    if(cache.epoch!=e.epoch() || cache.pid!=e.pid()) cache={e.epoch(),e.pid(),{}};
    std::array<player::TransformLayout,160> attempted{}; size_t used=0;
    auto try_layout=[&](player::TransformLayout l) {
        if(!layout_ok(l,e.pid()) || used>=attempted.size()) return false;
        for(size_t i=0;i<used;++i) if(layout_equal(attempted[i],l)) return false;
        attempted[used++]=l;
        if(!evaluate_pose(e,native,root,l,out,stats)) return false;
        cache.valid=chosen=l; return true;
    };
    if(try_layout(cache.valid) || try_layout(roster)) return true;
    const auto now=diag::now_ms();
    if(now<cache.next_probe_ms) return false;
    cache.next_probe_ms=now+700;
    // These native layouts are candidates, not offsets from the managed dump.
    // Each is accepted only after the actual head, hips and connected rig agree.
    constexpr int pair[][2]={{0x18,0x20},{0x10,0x18},{0,8},{0x20,0x28}};
    const int candidates[]={roster.data_offset,0x38,0x28,0x30,0x20,0x18,0x40};
    for(int d:candidates) {
        if(d<0) continue;
        const int indices[]={d+8,roster.index_offset,d-8,0x10};
        for(int i:indices) {
            if(i<0 || i==d) continue;
            if(try_layout({d,i,roster.entries_offset,roster.parents_offset,e.pid()})) return true;
            for(const auto& p:pair) if(try_layout({d,i,p[0],p[1],e.pid()})) return true;
        }
    }
    return false;
}
struct NativeRefsCache {
    uint64_t epoch{},model{},binding{},wrapper{},dictionary{},entries{};
    uint32_t id{};
    int version{};
    long long validated_ms{};
    int refs{},native_count{};
    BoneRefs native{};
};
inline bool dict_token(Engine& e,uint64_t wrapper,uint64_t& dict,uint64_t& entries,int& version) {
    return e.read_value(wrapper+kWrapperDict,dict) && ptr(dict) &&
           e.read_value(dict+kEntries,entries) && ptr(entries) &&
           e.read_value(dict+kVersion,version);
}
inline const char* sample(uint64_t base, uint64_t object, uint32_t id,
                          const Vector3& root, player::TransformLayout layout,
                          rig_snapshot::Pose& out,AcquisitionStats& stats,player::TransformLayout& chosen) {
    namespace f=astra::offsets::field;
    namespace t=astra::offsets::typeinfo;
    namespace m=astra::offsets::managed;
    auto& e=memv2::engine(); out={}; stats={}; chosen={};
    const auto epoch=e.epoch();
    uint32_t current{};
    if(!id || !e.read_value(object+v100::net_object_id,current) || current!=id) return "actor-identity";
    const auto model=model_part(e,object,type(e,base,t::kModel));
    if(!model) return "model-bis-unavailable";
    uint64_t binding{},dict{};
    if(!e.read_value(model+f::jgi::kCharacterBindings,binding) ||
       !named_class(e,binding,type(e,base,t::kCharacterBindings),"CharacterBindings")) return "character-bindings";
    if(!e.read_value(binding+f::character_bindings::kBones,dict) ||
       !named_class(e,dict,type(e,base,t::kBonesDictionary),"BonesDictionary")) return "bones-dictionary";
    if(!player::plausible_world_position(root)) return "actor-root";
    static thread_local std::unordered_map<uint64_t,NativeRefsCache> refs_cache;
    static thread_local uint64_t cache_epoch=0;
    if(cache_epoch!=epoch) { refs_cache.clear(); cache_epoch=epoch; }
    const auto now=diag::now_ms();
    uint64_t live_dict{},live_entries{}; int live_version{};
    const bool token_ok=dict_token(e,dict,live_dict,live_entries,live_version);
    BoneRefs native{};
    auto cached=refs_cache.find(object);
    const bool reuse=token_ok && cached!=refs_cache.end() &&
        cached->second.epoch==epoch && cached->second.id==id &&
        cached->second.model==model && cached->second.binding==binding &&
        cached->second.wrapper==dict && cached->second.dictionary==live_dict &&
        cached->second.entries==live_entries && cached->second.version==live_version &&
        now>=cached->second.validated_ms && now-cached->second.validated_ms<250;
    if(reuse) {
        native=cached->second.native;
        stats.refs=cached->second.refs; stats.native=cached->second.native_count;
    } else {
        if(cached!=refs_cache.end()) refs_cache.erase(cached);
        BoneRefs refs{};
        const bool dictionary_ok=read_dict(e,dict,refs);
        if(!dictionary_ok && !read_serialized(e,dict,refs)) return "generic-layout-not-validated";
        const auto transform_cls=type(e,base,skeleton110::kTransformType);
        for(int i=0;i<int(refs.size());++i) {
            if(!refs[i] || !rig_snapshot::wanted(i)) continue;
            ++stats.refs;
            if(!named_class(e,refs[i],transform_cls,"Transform")) continue;
            uint64_t address{};
            if(!e.read_value(refs[i]+m::kUnityObjectCachedPtr,address) || !native_ptr(address)) continue;
            native[i]=address; ++stats.native;
        }
        uint64_t after_dict{},after_entries{}; int after_version{};
        if(dictionary_ok && token_ok && has_core(native) &&
           dict_token(e,dict,after_dict,after_entries,after_version) &&
           after_dict==live_dict && after_entries==live_entries && after_version==live_version) {
            if(refs_cache.size()>=32) refs_cache.clear();
            refs_cache[object]={epoch,model,binding,dict,live_dict,live_entries,id,live_version,
                now,stats.refs,stats.native,native};
        }
    }
    if(!has_core(native)) { refs_cache.erase(object); return "missing-native-bones"; }
    rig_snapshot::Pose candidate{};
    if(!decode_pose(e,native,root,layout,candidate,stats,chosen)) {
        refs_cache.erase(object);
        if(stats.decoded<2) return "native-transform-decode";
        if(stats.nearby<2) return "bone-world-position";
        return "insufficient-validated-bones";
    }
    uint64_t b_after{},d_after{};
    if(e.epoch()!=epoch || !e.read_value(object+v100::net_object_id,current) || current!=id ||
       !e.read_value(model+f::jgi::kCharacterBindings,b_after) || b_after!=binding ||
       !e.read_value(binding+f::character_bindings::kBones,d_after) || d_after!=dict) {
        refs_cache.erase(object); return "actor-changed";
    }
    if(reuse) {
        uint64_t final_dict{},final_entries{}; int final_version{};
        if(!dict_token(e,dict,final_dict,final_entries,final_version) || final_dict!=live_dict ||
           final_entries!=live_entries || final_version!=live_version) {
            refs_cache.erase(object); return "dictionary-changed";
        }
    }
    out=candidate; return nullptr;
}
}
