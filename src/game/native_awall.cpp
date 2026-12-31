
// ================================================================================
// Protected source: @imguisource_bot
// Official channels: t.me/ImGui_Source_FIXNEY & t.me/il2cpp_src
// ================================================================================

#include "native_awall.hpp"
#include "native_collision.hpp"
#include "native_awall_refresh_policy.hpp"
#include "../other/memory.hpp"
#include <future>
#include <chrono>
#include <sys/resource.h>
#include <cstdio>
#include <cstring>
#include <exception>

namespace native_awall {
namespace {
struct remote {
    int pid=-1,fd=-1;
    explicit remote(int target):pid(target){char path[64];std::snprintf(path,sizeof(path),"/proc/%d/mem",pid);fd=::open(path,O_RDONLY|O_CLOEXEC);}
    ~remote(){if(fd>=0)::close(fd);}
    bool read(uint64_t address,void* data,size_t size){
        if(address<0x10000||address>=proc::kAddressLimit||!data||!size||
           size>8*1024*1024||address+size<address||address+size>proc::kAddressLimit)return false;
        iovec local{data,size},other{reinterpret_cast<void*>(address),size};
        const auto n=sys::vm_read(pid,&local,1,&other,1);
        if(n==static_cast<long>(size))return true;
        if(fd>=0&&::pread(fd,data,size,off_t(address))==static_cast<ssize_t>(size))return true;
        std::memset(data,0,size);return false;
    }
    struct range {uint64_t address;void* data;size_t size;};
    bool scatter(range* ranges,size_t count){
        if(count>128)return false;iovec local[128]{},other[128]{};size_t total=0;
        for(size_t i=0;i<count;++i){local[i]={ranges[i].data,ranges[i].size};other[i]={reinterpret_cast<void*>(ranges[i].address),ranges[i].size};total+=ranges[i].size;}
        if(sys::vm_read(pid,local,count,other,count)==static_cast<long>(total))return true;
        for(size_t i=0;i<count;++i)if(!read(ranges[i].address,ranges[i].data,ranges[i].size))return false;return true;
    }
};
using native_collision::value;
uint64_t find_rules(remote& read,uint64_t base,awall_geometry::rules& rules){
    const auto klass=value<uint64_t>(read,base+0xcd3b168);if(!native_collision::pointer(klass))return 0;
    char path[64];std::snprintf(path,sizeof(path),"/proc/%d/maps",read.pid);FILE* file=std::fopen(path,"r");if(!file)return 0;
    std::vector<uint64_t> buffer(131072);char line[1024]{};uint64_t found=0;awall_geometry::rules accepted{};bool ambiguous=false;
    while(std::fgets(line,sizeof(line),file)){
        unsigned long long begin=0,end=0;char permissions[5]{};
        if(std::sscanf(line,"%llx-%llx %4s",&begin,&end,permissions)!=3||permissions[0]!='r'||permissions[1]!='w'||end<=begin||end-begin>512ULL*1024*1024||std::strchr(line,'/')||std::strstr(line,"[stack"))continue;
        for(uint64_t address=begin;address<end;address+=buffer.size()*8){const size_t bytes=size_t(std::min<uint64_t>(end-address,buffer.size()*8));if(!read.read(address,buffer.data(),bytes))continue;
            for(size_t i=0;i<bytes/8;++i)if(buffer[i]==klass){awall_geometry::rules candidate{};const auto object=address+i*8;
                if(!native_collision::loss_rules(read,base,object,candidate))continue;
                if(found){for(size_t j=0;j<accepted.size();++j)if(accepted[j].present!=candidate[j].present||accepted[j].mode!=candidate[j].mode||accepted[j].value!=candidate[j].value)ambiguous=true;}
                else {found=object;accepted=candidate;}
            }
        }
    }
    std::fclose(file);if(ambiguous)return 0;if(found)rules=accepted;return found;
}
std::future<capture> job;
context requested{};
capture front;
long long last_success=0, last_refresh=0;
bool last_refresh_ok=false;
uint64_t next_revision=1;


}

capture collect(const context& identity,uint64_t cached_config){
    (void)::setpriority(PRIO_PROCESS,0,10);
    capture out;out.identity=identity;out.info.scene=identity.scene.name;const auto begin=diag::now_ms();remote read(identity.pid);
    auto fail=[&](const char* why){out.geometry.reset();out.info.ready=false;out.info.status=why;out.info.read_ms=float(diag::now_ms()-begin);return out;};
    if(identity.pid<=0||!identity.base||!native_collision::pointer(identity.world)||native_collision::type_name(read,identity.world)!="ggk")return fail("No active game world");
    auto scene_matches=[&](){map_detection::scene_snapshot scene;
        return map_detection::read_map_scene(identity.base,[&](uint64_t a,void* b,size_t n){return read.read(a,b,n);},[&](const std::string& name){return map_detection::canonical(name)==map_detection::canonical(identity.scene.name);},scene)&&scene==identity.scene;};
    if(!scene_matches())return fail("Scene changed during read");
    std::map<std::string,uint8_t> surfaces;if(!native_collision::surface_types(read,identity.base,surfaces)&&identity.need_rules)return fail("Surface catalog not ready");
    uint64_t registry=0;native_collision::registry_header header{};std::vector<native_collision::registry_entry> entries;
    if(!native_collision::registry(read,identity.base,registry,header,entries))return fail("Unity registry updating");
    std::unordered_map<int,uint64_t> objects;std::vector<native_collision::registry_entry> live;live.reserve(entries.size()/2);
    for(const auto& e:entries)if(e.hash<0xfffffffeu&&e.id&&native_collision::pointer(e.object)){objects[e.id]=e.object;live.push_back(e);}
    auto graph=std::make_shared<awall_geometry::graph>();std::map<uint64_t,bool> collider_types;std::map<uint16_t,uint8_t> tags;std::set<int> seen;
    std::vector<std::pair<uint64_t,int>> identities;identities.reserve(2048);
    struct native_identity {uint64_t vtable;int id,padding;};
    std::array<native_identity,128> values{};std::array<remote::range,128> ranges{};
    unsigned unsupported=0;
    for(size_t start=0;start<live.size();start+=128){const size_t count=std::min<size_t>(128,live.size()-start);
        for(size_t i=0;i<count;++i)ranges[i]={live[start+i].object,&values[i],sizeof(native_identity)};
        if(!read.scatter(ranges.data(),count))return fail("Unity objects updating");
        for(size_t i=0;i<count;++i){const auto& entry=live[start+i];const auto& object=values[i];if(object.id!=entry.id)continue;
            if(object.vtable<identity.base+0xc262950||object.vtable>=identity.base+0xd307bb8)continue;
            if(!collider_types.count(object.vtable))collider_types[object.vtable]=value<uint64_t>(read,object.vtable+0xd0)==identity.base+0x59d0e14;
            if(!collider_types[object.vtable])continue;
            const auto native=entry.object,go=value<uint64_t>(read,native+0x20);uint8_t flags[2]{};
            if(!native_collision::pointer(go)||!read.read(native+0x4c,flags,2))return fail("Could not read collider");
            // BulletLayer=14, trigger +4c, enabled +4d. Player hitboxes are other layers.
            if(flags[0]||flags[1]!=1||value<uint32_t>(read,go+0x40)!=14||!native_collision::active(read,go))continue;
            if(!native_collision::pointer(value<uint64_t>(read,native+0x30))||!value<uint64_t>(read,native+0x38))continue;
            const auto tag=value<uint16_t>(read,go+0x44);if(!tags.count(tag)){const auto name=native_collision::tag_name(read,identity.base,tag);const auto found=surfaces.find(name);tags[tag]=found==surfaces.end()?255:found->second;}
            const auto surface=tags[tag];if(surface==13||surface==15)continue;
            if(!seen.insert(entry.id).second)continue;
            const auto components=value<uint64_t>(read,go+0x20),transform=value<uint64_t>(read,components+8);matrix world{};
            if(!native_collision::pointer(transform)||value<uint64_t>(read,transform+0x20)!=go||!native_collision::world_matrix(read,transform,world))return fail("Collider transforms updating");
            native_collision::mesh shape;
            if(object.vtable==identity.base+0xc269268){Vector3 center{},size{};
                if(!read.read(native+0x60,&center,12)||!read.read(native+0x6c,&size,12)||!projection_math::finite_position(center)||!projection_math::finite_position(size)||size.x<=0||size.y<=0||size.z<=0)return fail("Invalid BoxCollider");
                shape=native_collision::box_mesh(center,size);
            }else if(object.vtable==identity.base+0xc2696f8){
                if(value<uint8_t>(read,native+0x60)){++unsupported;continue;}
                const auto id=value<int>(read,native+0x64);const auto found=objects.find(id);
                if(found==objects.end()||value<int>(read,found->second+8)!=id||!native_collision::read_mesh(read,value<uint64_t>(read,found->second+0x28),shape))return fail("Collider mesh unavailable");
                if(value<int>(read,native+0x64)!=id)return fail("Collider mesh changed");
            }else {++unsupported;continue;}
            if(!native_collision::append(*graph,entry.id,surface,shape,world))return fail("Geometry out of bounds");
            identities.emplace_back(native,entry.id);if(surface==255)++out.info.unknown_materials;
            if(value<int>(read,native+8)!=entry.id||value<uint64_t>(read,native+0x20)!=go)return fail("Collider changed during read");
        }
    }
    out.info.unsupported=unsupported;if(unsupported)return fail("Unsupported collider shapes");
    if(graph->triangles.empty())return fail("BulletLayer geometry not loaded");
    if(identity.need_rules){
        if(cached_config&&native_collision::loss_rules(read,identity.base,cached_config,graph->materials))out.config=cached_config;
        else out.config=find_rules(read,identity.base,graph->materials);
    }
    out.info.rules_ready=out.config!=0;
    for(const auto& [native,id]:identities)if(value<int>(read,native+8)!=id||value<uint8_t>(read,native+0x4d)!=1)return fail("Colliders changed during load");
    native_collision::registry_header final_header{};
    if(!read.read(registry,&final_header,sizeof(final_header))||std::memcmp(&header,&final_header,sizeof(header)))return fail("Collider registry changed during load");
    if(value<uint64_t>(read,identity.base+0xcfb60e0)!=registry||!scene_matches()||native_collision::type_name(read,identity.world)!="ggk")return fail("Game world changed during load");
    graph->build();out.geometry=std::move(graph);out.info.ready=true;out.info.colliders=out.geometry->bodies.size();out.info.triangles=out.geometry->triangles.size();out.info.read_ms=float(diag::now_ms()-begin);
    out.info.status=!identity.need_rules?"Visibility geometry ready":out.info.rules_ready?"Live map ready":"Geometry ready; penetration unavailable";return out;
}

void tick(bool enabled,const context& identity){
    const long long now=diag::now_ms();
    // A changed PID, library, map, world or engine epoch must invalidate the
    // previous mesh immediately. Never reuse it across identities.
    if (!(identity==requested) || !enabled) {
        front={};
        requested=identity;
        last_success=0;
        last_refresh=0;
        last_refresh_ok=false;
    }
    if (job.valid() &&
        job.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        capture candidate{};
        bool job_ok=false;
        try {
            candidate=job.get();
            job_ok=true;
        } catch (const std::exception& e) {
            last_refresh_ok=false;
            diag::log("LIVEAW", "geometry worker failed: %s", e.what());
        } catch (...) {
            last_refresh_ok=false;
            diag::log("LIVEAW", "geometry worker failed: unknown exception");
        }
        if (job_ok && enabled && candidate.identity==requested) {
            if (candidate.info.ready && candidate.geometry) {
                front=std::move(candidate);
                front.info.revision=(uint64_t(1)<<63)|next_revision++;
                last_success=now;
                last_refresh_ok=true;
                diag::log("LIVEAW", "scene=%s ready=1 bodies=%zu triangles=%zu read_ms=%.1f status=%s",
                          front.info.scene.c_str(),front.info.colliders,
                          front.info.triangles,front.info.read_ms,front.info.status.c_str());
            } else {
                last_refresh_ok=false;
                // Transient Unity registry updates are common during a match.
                // Preserve an already-verified same-session mesh only inside
                // the bounded freshness window; don't turn it into stale LOS.
                const bool retained=native_awall_refresh_policy::retain_after_failed_refresh(
                    front.info.ready && bool(front.geometry),last_success,now);
                diag::log("LIVEAW", "scene=%s refresh_failed=%s retained=%d age_ms=%lld read_ms=%.1f",
                          candidate.info.scene.c_str(),candidate.info.status.c_str(),int(retained),
                          last_success ? std::max(0LL,now-last_success) : -1LL,
                          candidate.info.read_ms);
                if (!retained) {
                    front=std::move(candidate);
                    last_success=0;
                }
            }
        }
    }
    if (!enabled || !identity.world || !identity.scene.scene) return;
    if (native_awall_refresh_policy::expired(front.info.ready,last_success,now)) {
        front={};
        front.info.scene=identity.scene.name;
        front.info.status="Verified geometry expired";
        last_success=0;
    }
    if (native_awall_refresh_policy::refresh_due(
            job.valid(),front.info.ready && bool(front.geometry) && last_refresh_ok,
            last_refresh,now)) {
        last_refresh=now;
        const auto config=front.config;
        try {
            job=std::async(std::launch::async,[identity,config](){return collect(identity,config);});
        } catch (const std::exception& e) {
            last_refresh_ok=false;
            diag::log("LIVEAW", "geometry worker launch failed: %s", e.what());
        } catch (...) {
            last_refresh_ok=false;
            diag::log("LIVEAW", "geometry worker launch failed: unknown exception");
        }
    }
    front.info.reading=job.valid();
    if (!front.info.ready && (front.info.status.empty() ||
         front.info.status=="Live Autowall disabled"))
        front.info.status="Reading live map";
}
void pause(){
    requested={};front={};last_success=0;last_refresh=0;last_refresh_ok=false;
}
information info(){return front.info;}
bool ready(uint64_t world){return world&&world==requested.world&&front.info.ready&&front.geometry;}
uint64_t revision(){return front.info.revision;}
float closest(uint64_t world,const Vector3& origin,const Vector3& direction,float distance){return ready(world)?front.geometry->closest(origin,direction,distance):0.f;}
awall_geometry::surface_hit trace(uint64_t world,const Vector3& origin,const Vector3& direction,float distance){return ready(world)?front.geometry->trace(origin,direction,distance):awall_geometry::surface_hit{};}
awall_geometry::graph::probe_result probe(uint64_t world,const Vector3& origin,const Vector3& direction,float distance,float budget){return ready(world)?front.geometry->probe(origin,direction,distance,budget):awall_geometry::graph::probe_result{};}
awall_geometry::result predict(uint64_t world,const Vector3& origin,const Vector3& target,float max_loss){return ready(world)?front.geometry->predict(origin,target,max_loss):awall_geometry::result{};}
}
