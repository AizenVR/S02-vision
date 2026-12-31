
// ================================================================================
// Проверенные сурсы в боте @imguisource_bot
// Официальный канал: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Второй канал: t.me/il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once
#include "awall_geometry.hpp"
#include "map_detection.hpp"
#include <cstring>
#include <map>
#include <set>

namespace native_collision {
inline bool address(uint64_t p){return p>=0x10000&&p<proc::kAddressLimit;}
inline bool pointer(uint64_t p){return address(p)&&(p&7)==0;}
template<class T,class Read> T value(Read& read,uint64_t address){T out{};read.read(address,&out,sizeof(out));return out;}
template<class Read> std::string type_name(Read& read,uint64_t object){
    if(!pointer(object))return {};const auto klass=value<uint64_t>(read,object),text=value<uint64_t>(read,klass+0x188);
    char name[96]{};if(!pointer(klass)||!address(text)||!read.read(text,name,sizeof(name))||!std::memchr(name,0,sizeof(name)))return {};
    for(char c:std::string(name))if(uint8_t(c)<32||uint8_t(c)>126)return {};return name;
}
template<class Read> std::string managed_text(Read& read,uint64_t object){
    if(type_name(read,object)!="String")return {};const int n=value<int>(read,object+0x10);if(n<1||n>96)return {};
    std::array<uint16_t,96> chars{};if(!read.read(object+0x14,chars.data(),size_t(n)*2))return {};
    std::string out;for(int i=0;i<n;++i){if(chars[i]<32||chars[i]>126)return {};out.push_back(char(chars[i]));}return out;
}
struct registry_header {uint64_t entries=0;uint32_t mask=0,pad=0;};
struct registry_entry {uint32_t hash=0,pad=0;int id=0,pad2=0;uint64_t object=0;};
static_assert(sizeof(registry_entry)==24);
template<class Read> bool registry(Read& read,uint64_t base,uint64_t& address,registry_header& header,std::vector<registry_entry>& entries){
    address=value<uint64_t>(read,base+0xcfb60e0);if(!pointer(address)||!read.read(address,&header,sizeof(header))||!pointer(header.entries)||(header.mask&7)||header.mask>0x1ffff8)return false;
    entries.resize(size_t(header.mask/8)+1);registry_header after{};
    return read.read(header.entries,entries.data(),entries.size()*sizeof(registry_entry))&&read.read(address,&after,sizeof(after))&&
        !std::memcmp(&header,&after,sizeof(header))&&value<uint64_t>(read,base+0xcfb60e0)==address;
}
template<class Read> std::string tag_name(Read& read,uint64_t base,uint16_t id){
    // Native GameObject.get_tag 537290C -> 53CEB94: TagManager asset map.
    const auto manager=value<uint64_t>(read,base+0xcfb6718),map=value<uint64_t>(read,manager+0x28);
    if(!pointer(manager)||!pointer(map))return {};const uint64_t end=map+8;uint64_t current=value<uint64_t>(read,end),selected=end;
    for(int i=0;pointer(current)&&i<128;++i){const auto key=value<uint32_t>(read,current+0x20);
        if(key>=id){selected=current;current=value<uint64_t>(read,current);}else current=value<uint64_t>(read,current+8);
    }
    if(selected==end||value<uint32_t>(read,selected+0x20)!=id)return {};
    unsigned char bytes[32]{},after[32]{};if(!read.read(selected+0x28,bytes,32)||bytes[31]>=0x40)return {};
    const unsigned length=31-bytes[31];if(length>31)return {};std::string out(reinterpret_cast<char*>(bytes),length);
    for(char c:out)if(uint8_t(c)<32||uint8_t(c)>126)return {};
    if(!read.read(selected+0x28,after,32)||std::memcmp(bytes,after,32)||value<uint64_t>(read,base+0xcfb6718)!=manager)return {};return out;
}
template<class Read> bool surface_types(Read& read,uint64_t base,std::map<std::string,uint8_t>& out){
    out.clear();const auto slot=value<uint64_t>(read,base+0xc8dc128),klass=value<uint64_t>(read,slot),statics=value<uint64_t>(read,klass+0xf8),dict=value<uint64_t>(read,statics+8);
    if(!pointer(klass)||type_name(read,dict)!="Dictionary`2")return false;
    const auto entries=value<uint64_t>(read,dict+0x18);const int count=value<int>(read,dict+0x20),free=value<int>(read,dict+0x28);const int version=value<int>(read,dict+0x2c);
    if(!pointer(entries)||count<1||count>64||free<0||free>count||value<uint64_t>(read,entries+0x18)<uint64_t(count))return false;
    std::vector<unsigned char> bytes(size_t(count)*24),check(bytes.size());if(!read.read(entries+0x20,bytes.data(),bytes.size()))return false;
    for(int i=0;i<count;++i){const auto e=bytes.data()+i*24;int hash=0;uint64_t key=0;std::memcpy(&hash,e,4);std::memcpy(&key,e+8,8);if(hash<0)continue;
        const auto name=managed_text(read,key);const uint8_t surface=e[16];if(surface>31||name.rfind("SurfaceType/",0)||!out.emplace(name,surface).second)return false;
    }
    return out.size()>=20&&read.read(entries+0x20,check.data(),check.size())&&bytes==check&&value<int>(read,dict+0x20)==count&&value<int>(read,dict+0x2c)==version&&value<uint64_t>(read,dict+0x18)==entries;
}
template<class Read> bool loss_rules(Read& read,uint64_t base,uint64_t serialized,awall_geometry::rules& rules){
    rules={};const auto klass=value<uint64_t>(read,base+0xcd3b168);
    if(!pointer(serialized)||!pointer(klass)||value<uint64_t>(read,serialized)!=klass)return false;
    const auto dict=value<uint64_t>(read,serialized+0x10);if(type_name(read,dict)!="Dictionary`2")return false;
    const auto entries=value<uint64_t>(read,dict+0x18);const int count=value<int>(read,dict+0x20),free=value<int>(read,dict+0x28),version=value<int>(read,dict+0x2c);
    if(!pointer(entries)||count<1||count>64||free<0||free>count||value<uint64_t>(read,entries+0x18)<uint64_t(count))return false;
    std::vector<unsigned char> bytes(size_t(count)*20),check(bytes.size());if(!read.read(entries+0x20,bytes.data(),bytes.size()))return false;
    unsigned accepted=0;
    for(int i=0;i<count;++i){const auto e=bytes.data()+i*20;int hash=0,mode=0,amount=0;std::memcpy(&hash,e,4);std::memcpy(&mode,e+12,4);std::memcpy(&amount,e+16,4);if(hash<0)continue;
        const unsigned key=e[8];if(key>31||rules[key].present||hash!=int(key)||(mode!=0&&mode!=1)||amount<0||amount>1000000)return false;
        rules[key]={true,mode,amount};++accepted;
    }
    return accepted>=10&&read.read(entries+0x20,check.data(),check.size())&&bytes==check&&value<int>(read,dict+0x20)==count&&value<int>(read,dict+0x2c)==version&&value<uint64_t>(read,dict+0x18)==entries&&value<uint64_t>(read,serialized+0x10)==dict;
}
template<class Read> bool active(Read& read,uint64_t go){
    std::set<uint64_t> seen;
    for(int depth=0;depth<128&&pointer(go);++depth){if(!seen.insert(go).second)return false;uint8_t flag=0;
        if(!read.read(go+0x47,&flag,1))return false;if(flag!=255)return flag==1;if(value<uint8_t>(read,go+0x46)!=1)return false;
        const auto components=value<uint64_t>(read,go+0x20),transform=value<uint64_t>(read,components+8),parent=value<uint64_t>(read,transform+0x68);
        if(!pointer(transform)||value<uint64_t>(read,transform+0x20)!=go)return false;if(!parent)return true;go=value<uint64_t>(read,parent+0x20);
    }return false;
}
struct transform_access {uint64_t hierarchy=0;int index=0,pad=0;};
struct transform_entry {Vector4 position,rotation,scale;};
inline matrix multiply(const matrix& a,const matrix& b){matrix out{};const float* source=&b.m11;float* dest=&out.m11;
    for(int i=0;i<4;++i){const auto c=projection_math::multiply(a,Vector4(source[i*4],source[i*4+1],source[i*4+2],source[i*4+3]));dest[i*4]=c.x;dest[i*4+1]=c.y;dest[i*4+2]=c.z;dest[i*4+3]=c.w;}return out;
}
inline matrix trs(const transform_entry& e){matrix m{};const auto x=projection_math::rotate(e.rotation,Vector3(e.scale.x,0,0)),y=projection_math::rotate(e.rotation,Vector3(0,e.scale.y,0)),z=projection_math::rotate(e.rotation,Vector3(0,0,e.scale.z));
    m.m11=x.x;m.m12=x.y;m.m13=x.z;m.m21=y.x;m.m22=y.y;m.m23=y.z;m.m31=z.x;m.m32=z.y;m.m33=z.z;m.m41=e.position.x;m.m42=e.position.y;m.m43=e.position.z;m.m44=1;return m;
}
template<class Read> bool world_matrix(Read& read,uint64_t native,matrix& output){
    transform_access access{},after{};if(!read.read(native+0x28,&access,sizeof(access))||!pointer(access.hierarchy)||access.index<0||access.index>32767)return false;
    const auto entries=value<uint64_t>(read,access.hierarchy+0x18),parents=value<uint64_t>(read,access.hierarchy+0x20);if(!pointer(entries)||!pointer(parents))return false;
    std::vector<int> path,links;int index=access.index;
    while(index>=0&&path.size()<128){if(index>32767||std::find(path.begin(),path.end(),index)!=path.end())return false;int parent=-2;if(!read.read(parents+uint64_t(index)*4,&parent,4)||parent<-1||parent>32767)return false;path.push_back(index);links.push_back(parent);index=parent;}
    if(index!=-1||path.empty())return false;std::vector<transform_entry> first(path.size()),last(path.size());
    for(size_t i=0;i<path.size();++i)if(!read.read(entries+uint64_t(path[i])*48,&first[i],48))return false;
    for(size_t i=0;i<path.size();++i)if(!read.read(entries+uint64_t(path[i])*48,&last[i],48)||std::memcmp(&first[i],&last[i],48)||value<int>(read,parents+uint64_t(path[i])*4)!=links[i])return false;
    if(!read.read(native+0x28,&after,sizeof(after))||std::memcmp(&access,&after,sizeof(access))||value<uint64_t>(read,access.hierarchy+0x18)!=entries||value<uint64_t>(read,access.hierarchy+0x20)!=parents)return false;
    output={};output.m11=output.m22=output.m33=output.m44=1;
    for(size_t i=path.size();i-->0;){const auto& e=first[i];const float norm=e.rotation.x*e.rotation.x+e.rotation.y*e.rotation.y+e.rotation.z*e.rotation.z+e.rotation.w*e.rotation.w;
        if(!projection_math::finite_position(Vector3(e.position.x,e.position.y,e.position.z))||!projection_math::finite_position(Vector3(e.scale.x,e.scale.y,e.scale.z))||!std::isfinite(norm)||std::fabs(norm-1)>.02f)return false;
        output=multiply(output,trs(e));
    }return true;
}
struct mesh {std::vector<Vector3> vertices;std::vector<uint32_t> indices;};
template<class Read> bool read_mesh(Read& read,uint64_t data,mesh& out){
    out={};unsigned char first[0x100]{},last[0x100]{};if(!pointer(data)||!read.read(data,first,sizeof(first)))return false;
    auto u32=[&](size_t o){uint32_t v=0;std::memcpy(&v,first+o,4);return v;};auto u64=[&](size_t o){uint64_t v=0;std::memcpy(&v,first+o,8);return v;};
    const auto nv=u32(0x78),format=u32(0xc0);const auto vb=u64(0x98),ib=u64(0xa0),index_bytes=u64(0xb0),subs=u64(0xc8),count=u64(0xd8);
    const unsigned stream=first[8],offset=first[9],position_format=first[10],dimensions=first[11]&15;
    if(!nv||nv>20000||stream>=4||position_format||dimensions!=3||format>1||!pointer(vb)||!pointer(ib)||!pointer(subs)||!count||count>32||!index_bytes||index_bytes>480000)return false;
    const auto start=u32(0x40+stream*12+4),stride=u32(0x40+stream*12+8);if(stride<12||stride>128||offset+12>stride||uint64_t(start)+uint64_t(nv)*stride>u64(0x80))return false;
    std::vector<unsigned char> vertices(size_t(nv)*stride),indices(size_t(index_bytes),0),descriptors(size_t(count)*0x38);
    if(!read.read(vb+start,vertices.data(),vertices.size())||!read.read(ib,indices.data(),indices.size())||!read.read(subs,descriptors.data(),descriptors.size()))return false;
    out.vertices.resize(nv);
    for(size_t i=0;i<nv;++i){std::memcpy(&out.vertices[i],vertices.data()+i*stride+offset,12);if(!projection_math::finite_position(out.vertices[i]))return false;}
    for(size_t i=0;i<count;++i){uint32_t d[4]{};std::memcpy(d,descriptors.data()+i*0x38+0x20,16);const unsigned bytes=format?4:2;
        if(d[2]!=0||d[1]%3||uint64_t(d[0])+uint64_t(d[1])*bytes>index_bytes||out.indices.size()+d[1]>120000||d[3]>=nv)return false;
        for(uint32_t j=0;j<d[1];++j){uint32_t id=0;std::memcpy(&id,indices.data()+d[0]+size_t(j)*bytes,bytes);if(uint64_t(id)+d[3]>=nv)return false;out.indices.push_back(id+d[3]);}
    }
    auto stable=[&](uint64_t address,const std::vector<unsigned char>& bytes){std::vector<unsigned char> check(bytes.size());return read.read(address,check.data(),check.size())&&check==bytes;};
    return !out.indices.empty()&&read.read(data,last,sizeof(last))&&!std::memcmp(first,last,sizeof(first))&&stable(vb+start,vertices)&&stable(ib,indices)&&stable(subs,descriptors);
}
inline mesh box_mesh(const Vector3& center,const Vector3& size){
    mesh out;for(int i=0;i<8;++i)out.vertices.push_back(center+Vector3((i&1?1.f:-1.f)*size.x*.5f,(i&2?1.f:-1.f)*size.y*.5f,(i&4?1.f:-1.f)*size.z*.5f));
    out.indices={0,2,1,1,2,3,4,5,6,5,7,6,0,4,2,4,6,2,1,3,5,3,7,5,0,1,4,1,5,4,2,6,3,6,7,3};return out;
}
inline bool append(awall_geometry::graph& graph,int id,uint8_t surface,const mesh& shape,const matrix& world){
    if(shape.vertices.empty()||shape.indices.empty()||graph.bodies.size()>=10000||graph.triangles.size()+shape.indices.size()/3>1000000)return false;
    std::vector<Vector3> positions;positions.reserve(shape.vertices.size());
    for(const auto& p:shape.vertices){const auto q=projection_math::multiply(world,Vector4(p.x,p.y,p.z,1));const Vector3 point(q.x,q.y,q.z);if(!projection_math::finite_position(point))return false;positions.push_back(point);}
    const auto owner=uint32_t(graph.bodies.size());graph.bodies.push_back({id,surface,awall_geometry::closed_mesh(shape.vertices,shape.indices)});
    for(size_t i=0;i+2<shape.indices.size();i+=3){if(shape.indices[i]>=positions.size()||shape.indices[i+1]>=positions.size()||shape.indices[i+2]>=positions.size())return false;
        awall_geometry::triangle t{positions[shape.indices[i]],positions[shape.indices[i+1]],positions[shape.indices[i+2]],{},owner};
        if(Vector3::Magnitude(Vector3::Cross(t.b-t.a,t.c-t.a))<1e-8f)continue;t.box.add(t.a);t.box.add(t.b);t.box.add(t.c);graph.triangles.push_back(t);
    }return true;
}
}
