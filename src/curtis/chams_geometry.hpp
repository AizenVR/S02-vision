
// ================================================================================
// Verified source from @imguisource_bot
// Main chat/ch: @ImGui_Source_FIXNEY (ImGui Source)
// Reserve: @il2cpp_src (shit src 🧨)
// ================================================================================

// CurtisDLC: bounded, read-only mesh extraction and skeletal animation.
#pragma once
#include "collision_math.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <vector>

namespace chams_geometry {
using Matrix = collision_matrix;
constexpr size_t max_bones = 128, max_vertices = 20000, max_indices = 120000;
inline bool pointer(uint64_t p) { return p >= 0x10000 && p < collision_math::address_limit && !(p & 7); }
inline Matrix identity() { Matrix m{}; m.m11=m.m22=m.m33=m.m44=1; return m; }
inline Matrix multiply(const Matrix& a,const Matrix& b) {
    Matrix out{};const float* p=&b.m11;float* q=&out.m11;
    for(int c=0;c<4;++c) {
        const auto v=collision_math::multiply(a,{p[c*4],p[c*4+1],p[c*4+2],p[c*4+3]});
        q[c*4]=v.x;q[c*4+1]=v.y;q[c*4+2]=v.z;q[c*4+3]=v.w;
    }return out;
}
inline bool potentially_visible(const Matrix& clip,const Vector3& anchor) {
    // Every submitted skinned vertex is validated within 4 m of this anchor.
    // Reject only if that entire conservative box is outside one clip plane.
    unsigned common=63;
    for(unsigned corner=0;corner<8;++corner) {
        const auto p=collision_math::multiply(clip,{anchor.x+(corner&1?4.f:-4.f),
            anchor.y+(corner&2?4.f:-4.f),anchor.z+(corner&4?4.f:-4.f),1});
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||!std::isfinite(p.w))return true;
        const unsigned outside=(p.x < -p.w?1:0)|(p.x > p.w?2:0)|(p.y < -p.w?4:0)|
            (p.y > p.w?8:0)|(p.z < -p.w?16:0)|(p.z > p.w?32:0);
        common&=outside;if(!common)return true;
    }
    return common==0;
}
inline bool affine(const Matrix& m) {
    const float* p=&m.m11;for(int i=0;i<16;++i)if(!std::isfinite(p[i])||std::fabs(p[i])>100000)return false;
    return std::fabs(m.m14)<.001f&&std::fabs(m.m24)<.001f&&std::fabs(m.m34)<.001f&&std::fabs(m.m44-1)<.001f;
}
struct Transform { Vector4 position,rotation,scale; };
static_assert(sizeof(Transform)==48);
inline bool valid(const Transform& t) {
    const float q=t.rotation.x*t.rotation.x+t.rotation.y*t.rotation.y+t.rotation.z*t.rotation.z+t.rotation.w*t.rotation.w;
    return collision_math::finite_position({t.position.x,t.position.y,t.position.z})&&
        collision_math::finite_position({t.scale.x,t.scale.y,t.scale.z})&&std::isfinite(q)&&std::fabs(q-1)<.05f&&
        std::fabs(t.scale.x)>.00001f&&std::fabs(t.scale.y)>.00001f&&std::fabs(t.scale.z)>.00001f;
}
inline Matrix trs(const Transform& t) {
    Matrix m=identity();
    const auto x=collision_math::rotate(t.rotation,{t.scale.x,0,0});
    const auto y=collision_math::rotate(t.rotation,{0,t.scale.y,0});
    const auto z=collision_math::rotate(t.rotation,{0,0,t.scale.z});
    m.m11=x.x;m.m12=x.y;m.m13=x.z;m.m21=y.x;m.m22=y.y;m.m23=y.z;
    m.m31=z.x;m.m32=z.y;m.m33=z.z;m.m41=t.position.x;m.m42=t.position.y;m.m43=t.position.z;return m;
}
struct Vertex { Vector3 position{},normal{};std::array<float,4> weights{};std::array<uint16_t,4> bones{}; };
static_assert(sizeof(Vertex)==48);
struct Mesh {
    struct Bounds { Vector3 low{},high{};bool present{}; };
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices,edges;
    std::vector<Matrix> bindposes;
    std::array<bool,max_bones> used{};
    std::array<Bounds,max_bones> bounds{};
};
static_assert(max_vertices<=0x10000);
inline void build_edges(Mesh& mesh) {
    mesh.edges.clear();
    mesh.edges.reserve(mesh.indices.size());
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        const uint32_t triangle[3]={mesh.indices[i],mesh.indices[i+1],mesh.indices[i+2]};
        for(size_t e=0;e<3;++e) {
            const uint32_t a=triangle[e],b=triangle[(e+1)%3];
            const uint32_t lo=std::min(a,b),hi=std::max(a,b);
            mesh.edges.push_back((lo<<16)|hi);
        }
    }
    std::sort(mesh.edges.begin(),mesh.edges.end());
    mesh.edges.erase(std::unique(mesh.edges.begin(),mesh.edges.end()),mesh.edges.end());
    const size_t unique=mesh.edges.size();
    mesh.edges.resize(unique*2);
    for(size_t i=unique;i>0;--i) {
        const uint32_t key=mesh.edges[i-1];
        mesh.edges[(i-1)*2]=key>>16;
        mesh.edges[(i-1)*2+1]=key&0xffffu;
    }
}
template<class Read,class T> bool value(Read& r,uint64_t a,T& v) { return r.read(a,&v,sizeof(v)); }
template<class Read> bool stable(Read& r,uint64_t a,const void* p,size_t n) {
    if(!n)return false;
    std::array<unsigned char,8192> check{};
    const auto* expected=static_cast<const unsigned char*>(p);
    for(size_t offset=0;offset<n;offset+=check.size()) {
        const size_t chunk=std::min(check.size(),n-offset);
        if(!r.read(a+offset,check.data(),chunk)||std::memcmp(check.data(),expected+offset,chunk))return false;
    }
    return true;
}
inline bool mesh_header_equal(const std::array<unsigned char,0x1a0>& a,const std::array<unsigned char,0x1a0>& b) {
    // Compare every field consumed by read_mesh, not unrelated bookkeeping.
    constexpr std::array<std::array<size_t,2>,16> fields{{
        {8,56},{0x44,48},{0x78,4},{0x80,8},{0x98,8},{0xa0,8},{0xb0,8},{0xc0,4},
        {0xc8,8},{0xd8,8},{0xe8,8},{0xf8,8},{0x148,8},{0x158,8},{0x40,4},{0x74,4}}};
    for(auto f:fields)if(std::memcmp(a.data()+f[0],b.data()+f[0],f[1]))return false;
    return true;
}
template<class Read> bool stable_mesh_header(Read& r,uint64_t address,const std::array<unsigned char,0x1a0>& header) {
    std::array<unsigned char,0x1a0> check;
    return r.read(address,check.data(),check.size())&&mesh_header_equal(header,check);
}
struct RegistryHeader { uint64_t entries{};uint32_t mask{},pad{}; };
struct RegistryEntry { uint32_t hash{},pad{};int id{},pad2{};uint64_t object{}; };
static_assert(sizeof(RegistryEntry)==24);
struct Registry { uint64_t root{};RegistryHeader header{}; };
// This RVA is also used by the existing 1.1.0 native_collision decoder.
inline constexpr uint64_t registry_rva=0xcfb60e0;
template<class Read> bool registry(Read& r,uint64_t base,Registry& out) {
    out={};return value(r,base+registry_rva,out.root)&&pointer(out.root)&&value(r,out.root,out.header)&&
        pointer(out.header.entries)&&!(out.header.mask&7)&&out.header.mask<=0x1ffff8;
}
template<class Read> bool current(Read& r,uint64_t base,const Registry& before) {
    Registry after{};return registry(r,base,after)&&after.root==before.root&&
        after.header.entries==before.header.entries&&after.header.mask==before.header.mask;
}
template<class Read> bool instance(Read& r,const Registry& reg,int id,uint64_t& object,uint64_t* location=nullptr) {
    object=0;if(!id)return false;
    const uint32_t hash=uint32_t(id)*0x9e3779b1U;uint32_t offset=hash&reg.header.mask,step=8;
    const size_t limit=std::min<size_t>(512,size_t(reg.header.mask/8)+1);
    for(size_t i=0;i<limit;++i) {
        RegistryEntry entry{};const uint64_t address=reg.header.entries+uint64_t(offset)*3;
        if(!value(r,address,entry)||entry.hash==0xffffffffU)return false;
        if(entry.hash==(hash&~3U)&&entry.id==id) {
            int actual=0;RegistryEntry check{};
            if(!pointer(entry.object)||!value(r,entry.object+8,actual)||actual!=id||
                !value(r,address,check)||std::memcmp(&entry,&check,sizeof(entry)))return false;
            object=entry.object;if(location)*location=address;return true;
        }offset=(offset+step)&reg.header.mask;step+=8;
    }return false;
}

// MeshData layout shared with native_collision::read_mesh. No engine calls.
template<class Read> bool read_mesh(Read& r,uint64_t data,size_t bone_count,Mesh& output,
    std::array<unsigned char,0x1a0>* fingerprint=nullptr) {
    output={};if(!pointer(data)||!bone_count||bone_count>max_bones)return false;
    std::array<unsigned char,0x1a0> header{};
    if(!r.read(data,header.data(),header.size()))return false;
    auto u32=[&](size_t o){uint32_t v=0;std::memcpy(&v,header.data()+o,4);return v;};
    auto u64=[&](size_t o){uint64_t v=0;std::memcpy(&v,header.data()+o,8);return v;};
    const uint32_t nv=u32(0x78),index_format=u32(0xc0);
    const uint64_t vb=u64(0x98),ib=u64(0xa0),vb_bytes=u64(0x80),ib_bytes=u64(0xb0);
    const uint64_t sub=u64(0xc8),sub_count=u64(0xd8),bind=u64(0xe8),nb=u64(0xf8);
    if(!nv||nv>max_vertices||index_format>1||!pointer(vb)||!pointer(ib)||!pointer(sub)||!pointer(bind)||
        !vb_bytes||vb_bytes>4*1024*1024||!ib_bytes||ib_bytes>max_indices*4||
        !sub_count||sub_count>32||nb!=bone_count)return false;
    struct Channel {unsigned offset{},stride{},start{},format{},dimensions{},size{};};
    auto channel=[&](unsigned semantic,Channel& c) {
        const unsigned stream=header[8+semantic*4];c.offset=header[9+semantic*4];
        c.format=header[10+semantic*4];c.dimensions=header[11+semantic*4]&15;
        if(stream>=4||!c.dimensions||c.dimensions>4)return false;
        c.start=u32(0x44+stream*12);c.stride=u32(0x48+stream*12);
        c.size=c.format==0||c.format==10||c.format==11?4:c.format==1||c.format==4||c.format==8||c.format==9?2:
            c.format==2||c.format==6||c.format==7?1:0;
        return c.size&&c.stride&&c.stride<=128&&c.offset+c.size*c.dimensions<=c.stride&&
            uint64_t(c.start)+uint64_t(nv)*c.stride<=vb_bytes;
    };
    Channel pos{},weights{},bones{};
    if(!channel(0,pos)||pos.dimensions!=3||(pos.format!=0&&pos.format!=1))return false;
    const bool embedded=channel(12,weights)&&channel(13,bones)&&weights.dimensions==bones.dimensions;
    const uint64_t legacy=u64(0x148),legacy_count=u64(0x158);
    if(!embedded&&(!pointer(legacy)||legacy_count!=nv))return false;
    std::vector<unsigned char> vertices(size_t(vb_bytes),0),indices(size_t(ib_bytes),0),submeshes(size_t(sub_count)*0x38),old_weights;
    Mesh mesh;mesh.vertices.resize(nv);mesh.bindposes.resize(nb);
    if(!r.read(vb,vertices.data(),vertices.size())||!r.read(ib,indices.data(),indices.size())||
        !r.read(sub,submeshes.data(),submeshes.size())||!r.read(bind,mesh.bindposes.data(),nb*64))return false;
    for(const auto& b:mesh.bindposes)if(!affine(b))return false;
    if(!embedded) {old_weights.resize(size_t(nv)*32);if(!r.read(legacy,old_weights.data(),old_weights.size()))return false;}
    auto scalar=[&](const Channel& c,size_t vertex,unsigned component,double& out) {
        const auto* p=vertices.data()+c.start+vertex*c.stride+c.offset+component*c.size;
        if(c.format==0){float v;std::memcpy(&v,p,4);out=v;}
        else if(c.format==10){uint32_t v;std::memcpy(&v,p,4);out=v;}
        else if(c.format==11){int32_t v;std::memcpy(&v,p,4);out=v;}
        else if(c.format==4||c.format==8){uint16_t v;std::memcpy(&v,p,2);out=c.format==4?double(v)/65535:v;}
        else if(c.format==9){int16_t v;std::memcpy(&v,p,2);out=v;}
        else if(c.format==2||c.format==6)out=c.format==2?double(*p)/255:*p;
        else if(c.format==7)out=static_cast<int8_t>(*p);
        else if(c.format==1){uint16_t v;std::memcpy(&v,p,2);const unsigned e=(v>>10)&31,m=v&1023;
            if(e==31)return false;out=e?std::ldexp(double(m+1024),int(e)-25):std::ldexp(double(m),-24);if(v&0x8000)out=-out;}
        else return false;return std::isfinite(out);
    };
    for(size_t i=0;i<nv;++i) {
        auto& v=mesh.vertices[i];double x=0;
        for(unsigned k=0;k<3;++k){if(!scalar(pos,i,k,x)||std::fabs(x)>10000)return false;(&v.position.x)[k]=float(x);}
        float total=0;
        for(unsigned k=0;k<4;++k) {
            double weight=0,index=0;
            if(embedded){if(k>=weights.dimensions)continue;if(!scalar(weights,i,k,weight)||!scalar(bones,i,k,index))return false;}
            else {float w;int32_t b;std::memcpy(&w,old_weights.data()+i*32+k*4,4);std::memcpy(&b,old_weights.data()+i*32+16+k*4,4);weight=w;index=b;}
            if(!std::isfinite(weight)||weight<0||weight>1.001||!std::isfinite(index)||index<0||index>=nb||std::floor(index)!=index)return false;
            v.weights[k]=float(weight);v.bones[k]=uint16_t(index);total+=float(weight);
            if(weight>0)mesh.used[size_t(index)]=true;
        }
        if(total<.001f||total>1.05f)return false;
        for(float& w:v.weights)w/=total;
        for(size_t k=0;k<4;++k)if(v.weights[k]>0) {
            auto& bound=mesh.bounds[v.bones[k]];
            if(!bound.present){bound.low=bound.high=v.position;bound.present=true;}
            else for(size_t axis=0;axis<3;++axis) {
                (&bound.low.x)[axis]=std::min((&bound.low.x)[axis],(&v.position.x)[axis]);
                (&bound.high.x)[axis]=std::max((&bound.high.x)[axis],(&v.position.x)[axis]);
            }
        }
    }
    for(size_t s=0;s<sub_count;++s) {
        uint32_t d[4]{};std::memcpy(d,submeshes.data()+s*0x38+0x20,16);const unsigned bytes=index_format?4:2;
        if(d[2]!=0||d[1]%3||uint64_t(d[0])+uint64_t(d[1])*bytes>ib_bytes||
            mesh.indices.size()+d[1]>max_indices||d[3]>=nv)return false;
        for(uint32_t k=0;k<d[1];++k){uint32_t j=0;std::memcpy(&j,indices.data()+d[0]+size_t(k)*bytes,bytes);if(uint64_t(j)+d[3]>=nv)return false;mesh.indices.push_back(j+d[3]);}
    }
    if(mesh.indices.empty())return false;
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
        const auto normal=Vector3::Cross(mesh.vertices[b].position-mesh.vertices[a].position,mesh.vertices[c].position-mesh.vertices[a].position);
        mesh.vertices[a].normal+=normal;mesh.vertices[b].normal+=normal;mesh.vertices[c].normal+=normal;
    }
    for(auto& v:mesh.vertices){const float n=Vector3::Magnitude(v.normal);v.normal=n>.000001f?v.normal*(1.f/n):Vector3{0,1,0};}
    build_edges(mesh);
    if(!stable_mesh_header(r,data,header)||!stable(r,vb,vertices.data(),vertices.size())||
        !stable(r,ib,indices.data(),indices.size())||!stable(r,sub,submeshes.data(),submeshes.size())||
        !stable(r,bind,mesh.bindposes.data(),nb*64)||(!embedded&&!stable(r,legacy,old_weights.data(),old_weights.size())))return false;
    if(fingerprint)*fingerprint=header;output=std::move(mesh);return true;
}

struct BoneVector { uint64_t data{},allocator{},count{},capacity{}; };
struct Access { uint64_t hierarchy{};int index{},padding{}; };
struct TransformLayout { unsigned data=0x28,index=0x30,entries=0x18,parents=0x20; };
struct Cache {
    uint64_t renderer{},native{},mesh_native{},mesh_data{},bind_data{};
    int renderer_id{},mesh_id{};
    Registry registry{};BoneVector bones{};
    std::array<int,max_bones> ids{};
    std::array<uint64_t,max_bones> transforms{},locations{};
    std::array<unsigned char,0x1a0> mesh_header{};
    std::shared_ptr<const Mesh> geometry;
};
struct Workspace {
    std::vector<int> links,check_links;
    std::vector<Transform> nodes,check;
    std::vector<Matrix> world;
    std::vector<unsigned char> ready;
    size_t capacity_bytes() const {
        return (links.capacity()+check_links.capacity())*sizeof(int)+
            (nodes.capacity()+check.capacity())*sizeof(Transform)+world.capacity()*sizeof(Matrix)+ready.capacity();
    }
};
template<class Read> bool current(Read& r,uint64_t base,const Cache& c);
template<class Read> bool initialize(Read& r,uint64_t base,uint64_t renderer,Cache& output,const char*& stage,
                                     const std::array<const Cache*,16>& reusable={}) {
    output={};Cache c{};c.renderer=renderer;stage="Renderer native identity";
    if(!pointer(renderer)||!value(r,renderer+0x10,c.native)||!pointer(c.native)||
        !value(r,c.native+8,c.renderer_id)||!registry(r,base,c.registry))return false;
    uint64_t registered=0;
    if(!instance(r,c.registry,c.renderer_id,registered)||registered!=c.native)return false;
    stage="Renderer bones / shared mesh";
    if(!value(r,c.native+0x1f8,c.bones)||!pointer(c.bones.data)||!c.bones.count||c.bones.count>max_bones||
        c.bones.capacity<c.bones.count||c.bones.capacity>4096||
        !r.read(c.bones.data,c.ids.data(),size_t(c.bones.count)*4)||!value(r,c.native+0x1e0,c.mesh_id)||
        !instance(r,c.registry,c.mesh_id,c.mesh_native)||!value(r,c.mesh_native+0x28,c.mesh_data)||!pointer(c.mesh_data))return false;
    stage="Model CPU geometry unavailable / unsupported layout";
    for(const Cache* other:reusable)if(other&&other!=&output&&other->geometry&&other->mesh_id==c.mesh_id&&
        other->mesh_native==c.mesh_native&&other->mesh_data==c.mesh_data&&
        other->geometry->bindposes.size()==c.bones.count&&current(r,base,*other)) {
        c.geometry=other->geometry;c.mesh_header=other->mesh_header;c.bind_data=other->bind_data;break;
    }
    if(!c.geometry) {
        auto mesh=std::make_shared<Mesh>();if(!read_mesh(r,c.mesh_data,size_t(c.bones.count),*mesh,&c.mesh_header))return false;
        c.geometry=std::move(mesh);
        if(!value(r,c.mesh_data+0xe8,c.bind_data))return false;
    }
    stage="Bone instance registry";
    for(size_t b=0;b<c.bones.count;++b)if(c.geometry->used[b]&&
        !instance(r,c.registry,c.ids[b],c.transforms[b],&c.locations[b]))return false;
    if(!current(r,base,c.registry))return false;
    output=std::move(c);return true;
}
template<class Read> bool current(Read& r,uint64_t base,const Cache& c) {
    if(!c.geometry||!current(r,base,c.registry))return false;
    uint64_t native=0,data=0,bind=0,count=0;int mesh=0,id=0;BoneVector bones{};
    return value(r,c.renderer+0x10,native)&&native==c.native&&value(r,c.native+8,id)&&id==c.renderer_id&&
        value(r,c.native+0x1e0,mesh)&&mesh==c.mesh_id&&value(r,c.mesh_native+0x28,data)&&data==c.mesh_data&&
        value(r,c.mesh_native+8,id)&&id==c.mesh_id&&value(r,c.mesh_data+0xe8,bind)&&bind==c.bind_data&&
        value(r,c.mesh_data+0xf8,count)&&count==c.geometry->bindposes.size()&&
        value(r,c.native+0x1f8,bones)&&bones.data==c.bones.data&&bones.count==c.bones.count&&
        stable_mesh_header(r,c.mesh_data,c.mesh_header)&&stable(r,bones.data,c.ids.data(),size_t(bones.count)*4)&&
        stable(r,bind,c.geometry->bindposes.data(),size_t(count)*64);
}
// A nonnegative weighted sum stays in a convex ball if every influence is in
// that ball. An AABB-corner proof avoids skinning all vertices on the CPU.
// Inconclusive bounds fall back to the original exact check.
inline bool bounded(const Mesh& mesh,const std::array<Matrix,max_bones>& palette,const Vector3& anchor) {
    for(size_t bone=0;bone<mesh.bindposes.size();++bone)if(mesh.used[bone]) {
        const auto& bound=mesh.bounds[bone];if(!bound.present)return false;
        for(unsigned corner=0;corner<8;++corner) {
            const auto p=collision_math::multiply(palette[bone],{
                corner&1?bound.high.x:bound.low.x,corner&2?bound.high.y:bound.low.y,
                corner&4?bound.high.z:bound.low.z,1});
            const Vector3 q{p.x,p.y,p.z};
            if(!collision_math::finite_position(q)||Vector3::SqrMagnitude(q-anchor)>15.99f)return false;
        }
    }
    return true;
}
template<class Read> bool sample(Read& r,uint64_t base,const Cache& c,const Vector3& anchor,
    std::array<Matrix,max_bones>& palette,const char*& stage,TransformLayout layout={},Workspace* workspace=nullptr) {
    Workspace local;Workspace& scratch=workspace?*workspace:local;
    palette.fill(identity());stage="Mesh generation changed";if(!current(r,base,c))return false;
    std::array<Access,max_bones> access{};uint64_t hierarchy=0;int maximum=0;
    stage="Bone hierarchy";
    if(layout.data<0x10||layout.index<0x10||layout.data>0xf8||layout.index>0xfc)return false;
    const size_t state_size=std::max(layout.data+8,layout.index+4)-8;
    auto bone_state=[&](uint64_t address,int& id,Access& out) {
        std::array<unsigned char,248> bytes;
        if(!r.read(address+8,bytes.data(),state_size))return false;
        std::memcpy(&id,bytes.data(),4);
        std::memcpy(&out.hierarchy,bytes.data()+layout.data-8,8);
        std::memcpy(&out.index,bytes.data()+layout.index-8,4);return true;
    };
    for(size_t b=0;b<c.bones.count;++b)if(c.geometry->used[b]) {
        RegistryEntry entry{};int id=0;
        if(!value(r,c.locations[b],entry)||entry.id!=c.ids[b]||entry.object!=c.transforms[b]||
            !bone_state(c.transforms[b],id,access[b])||id!=c.ids[b]||!pointer(access[b].hierarchy)||
            access[b].index<0||access[b].index>8192)return false;
        if(!hierarchy)hierarchy=access[b].hierarchy;
        if(hierarchy!=access[b].hierarchy)return false;maximum=std::max(maximum,access[b].index);
    }
    uint64_t entries=0,parents=0;
    if(!hierarchy||!value(r,hierarchy+layout.entries,entries)||!value(r,hierarchy+layout.parents,parents)||
        !pointer(entries)||!pointer(parents)||entries==parents)return false;
    stage="Animation snapshot changed";
    for(int attempt=0;attempt<2;++attempt) {
        auto& links=scratch.links;
        bool complete=false;
        for(int pass=0;pass<128;++pass) {
            links.resize(size_t(maximum)+1);if(!r.read(parents,links.data(),links.size()*4))return false;
            int needed=maximum;
            for(size_t b=0;b<c.bones.count;++b)if(c.geometry->used[b]) {
                int node=access[b].index,depth=0;
                while(node>=0&&node<=maximum&&depth++<128){const int next=links[size_t(node)];if(next < -1||next>8192||next==node)return false;needed=std::max(needed,next);node=next;}
                if(depth>=128)return false;
            }
            if(needed==maximum){complete=true;break;}maximum=needed;
        }
        if(!complete)return false;
        auto& nodes=scratch.nodes;auto& check=scratch.check;auto& check_links=scratch.check_links;
        nodes.resize(links.size());check.resize(links.size());check_links.resize(links.size());
        if(!r.read(entries,nodes.data(),nodes.size()*48)||!r.read(parents,check_links.data(),check_links.size()*4)||
            !r.read(entries,check.data(),check.size()*48))return false;
        if(links!=check_links)continue;
        auto& world=scratch.world;auto& ready=scratch.ready;world.resize(nodes.size());ready.assign(nodes.size(),0);bool changed=false;
        for(size_t b=0;b<c.bones.count;++b)if(c.geometry->used[b]) {
            std::array<int,128> path{};size_t depth=0;int node=access[b].index;
            while(node>=0) {
                if(size_t(node)>=nodes.size()||depth>=path.size()||!valid(nodes[size_t(node)]))return false;
                if(std::memcmp(&nodes[size_t(node)],&check[size_t(node)],48)){changed=true;break;}
                path[depth++]=node;node=links[size_t(node)];
            }
            if(changed)break;
            while(depth) {const size_t i=size_t(path[--depth]);if(ready[i])continue;
                const auto local=trs(nodes[i]);world[i]=links[i]<0?local:multiply(world[size_t(links[i])],local);ready[i]=true;}
            const auto& w=world[size_t(access[b].index)];
            if(!affine(w)||Vector3::Magnitude(Vector3{w.m41,w.m42,w.m43}-anchor)>4.f)return false;
            palette[b]=multiply(w,c.geometry->bindposes[b]);if(!affine(palette[b]))return false;
        }
        if(changed)continue;
        stage="Skinned vertex bounds";
        if(!bounded(*c.geometry,palette,anchor))for(const auto& v:c.geometry->vertices) {
            Vector3 p{};for(size_t k=0;k<4;++k)if(v.weights[k]>0){const auto q=collision_math::multiply(palette[v.bones[k]],{v.position.x,v.position.y,v.position.z,1});p+=Vector3{q.x,q.y,q.z}*v.weights[k];}
            if(!collision_math::finite_position(p)||Vector3::Magnitude(p-anchor)>4.f)return false;
        }
        stage="Skeleton identity changed";
        uint64_t final_entries=0,final_parents=0;
        if(!value(r,hierarchy+layout.entries,final_entries)||final_entries!=entries||
            !value(r,hierarchy+layout.parents,final_parents)||final_parents!=parents||!current(r,base,c))return false;
        for(size_t b=0;b<c.bones.count;++b)if(c.geometry->used[b]) {
            Access last{};RegistryEntry e{};int id=0;
            if(!bone_state(c.transforms[b],id,last)||id!=c.ids[b]||
                last.hierarchy!=access[b].hierarchy||last.index!=access[b].index||
                !value(r,c.locations[b],e)||e.id!=c.ids[b]||e.object!=c.transforms[b])return false;
        }
        stage="Ready";return true;
    }return false;
}
} // namespace chams_geometry
