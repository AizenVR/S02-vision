
// ================================================================================
// +------------------------------------------------+
// | TG Bot: @imguisource_bot                       |
// | ImGui Source: @ImGui_Source_FIXNEY                        |
// | shit src 🧨: @il2cpp_src                        |
// +------------------------------------------------+
// ================================================================================

#pragma once
#include "collider_geometry.hpp"
#include <array>
#include <cfloat>
#include <unordered_map>

namespace awall_geometry {
struct material_rule {bool present=false;int mode=0,value=0;};
using rules=std::array<material_rule,32>;
struct body {int id=0;uint8_t surface=255;bool closed=false;};
struct triangle {Vector3 a,b,c;collider_geometry::bounds box;uint32_t owner=0;};
enum class reason {invalid_input,clear,penetrated,contacts_overflow,invalid_owner,unknown_material,missing_rule,invalid_rule,unpaired_faces,open_density,ambiguous_faces,invalid_loss,budget_exceeded};
inline const char* reason_name(reason r){static const char* names[]={"invalid_input","clear","penetrated","contacts_overflow","invalid_owner","unknown_material","missing_rule","invalid_rule","unpaired_faces","open_density","ambiguous_faces","invalid_loss","budget_exceeded"};return names[unsigned(r)];}
struct surface_hit {bool hit=false;float distance=FLT_MAX;Vector3 normal{};uint32_t owner=UINT32_MAX;};
struct result {reason why=reason::invalid_input;uint8_t blocking_surface=255;int blocking_collider=0;bool valid=false,clear=false,penetrable=false;float loss=0,thickness=0,first=FLT_MAX;uint8_t surface=255;int collider=0;unsigned layers=0,fallback_layers=0;};
inline const char* surface_name(uint8_t id){
    static const char* names[]={"None","Glass","Cardboard","MetalGrate","Wood","Plaster","Tile","Metal","Concrete","Brick","SolidMetal","ThinMetal","ThinWood","Character","Ground","SurfaceMarkTrigger","SnowConcrete","SnowMetal","SnowGround","SolidMetalNoHole","Gravel","Grass","Paper","Water","GlassWaterfall","WoodSolid","GrassNoDecal"};
    return id<27?names[id]:id==29?"DropMetal":id==30?"DropGlass":id==31?"DropPaper":"Unknown";
}
inline bool ray_box(const Vector3& origin,const Vector3& direction,const collider_geometry::bounds& box,float max_distance){
    float lo=0,hi=max_distance;
    for(int i=0;i<3;++i){const float o=(&origin.x)[i],d=(&direction.x)[i],a=(&box.lo.x)[i],b=(&box.hi.x)[i];
        if(std::fabs(d)<1e-8f){if(o<a||o>b)return false;continue;}
        float x=(a-o)/d,y=(b-o)/d;if(x>y)std::swap(x,y);lo=std::max(lo,x);hi=std::min(hi,y);if(lo>hi)return false;
    }return true;
}
inline bool intersect(const Vector3& o,const Vector3& d,const triangle& t,float& distance){
    const auto e1=t.b-t.a,e2=t.c-t.a,h=Vector3::Cross(d,e2);const float det=Vector3::Dot(e1,h);
    if(std::fabs(det)<1e-8f)return false;
    const float f=1/det;const auto s=o-t.a;const float u=f*Vector3::Dot(s,h);if(u<0||u>1)return false;
    const auto q=Vector3::Cross(s,e1);const float v=f*Vector3::Dot(d,q);if(v<0||u+v>1)return false;
    distance=f*Vector3::Dot(e2,q);return std::isfinite(distance)&&distance>.0001f;
}
inline bool closed_mesh(const std::vector<Vector3>& vertices,const std::vector<uint32_t>& indices){
    std::unordered_map<collider_geometry::vertex_key,uint32_t,collider_geometry::vertex_hash> ids;
    std::vector<uint32_t> welded;welded.reserve(vertices.size());
    for(const auto& p:vertices){if(!projection_math::finite_position(p))return false;
        const collider_geometry::vertex_key key{std::llround(double(p.x)*10000),std::llround(double(p.y)*10000),std::llround(double(p.z)*10000)};
        auto [it,added]=ids.emplace(key,uint32_t(ids.size()));welded.push_back(it->second);
    }
    std::unordered_map<uint64_t,unsigned> edges;
    for(size_t i=0;i+2<indices.size();i+=3){
        if(indices[i]>=welded.size()||indices[i+1]>=welded.size()||indices[i+2]>=welded.size())return false;
        const uint32_t v[]={welded[indices[i]],welded[indices[i+1]],welded[indices[i+2]]};if(v[0]==v[1]||v[1]==v[2]||v[2]==v[0])continue;
        for(int j=0;j<3;++j){auto a=std::min(v[j],v[(j+1)%3]),b=std::max(v[j],v[(j+1)%3]);++edges[(uint64_t(a)<<32)|b];}
    }
    if(edges.empty())return false;for(const auto& [edge,count]:edges)if(count!=2)return false;return true;
}
struct graph {
    std::vector<body> bodies;std::vector<triangle> triangles;collider_geometry::tree tree;rules materials{};
    void build(){std::vector<collider_geometry::bounds> boxes;boxes.reserve(triangles.size());for(const auto& t:triangles)boxes.push_back(t.box);tree.build(boxes);}
    float closest(const Vector3& origin,const Vector3& direction,float distance)const {
        if(!projection_math::finite_position(origin)||!projection_math::finite_position(direction)||!std::isfinite(distance)||distance<=0)return 0;
        const float length=Vector3::Magnitude(direction);if(!std::isfinite(length)||std::fabs(length-1.f)>.001f)return 0;
        float best=FLT_MAX;
        tree.walk([&](const auto& box){return ray_box(origin,direction,box,std::min(distance,best));},[&](uint32_t i){float hit=0;if(intersect(origin,direction,triangles[i],hit)&&hit<distance&&hit<best)best=hit;});return best;
    }
    surface_hit trace(const Vector3& origin,const Vector3& direction,float distance)const {
        surface_hit out;
        if(!projection_math::finite_position(origin)||!projection_math::finite_position(direction)||!std::isfinite(distance)||distance<=0||std::fabs(Vector3::Magnitude(direction)-1.f)>.001f)return out;
        tree.walk([&](const auto& b){return ray_box(origin,direction,b,std::min(distance,out.distance));},[&](uint32_t i){
            const auto& t=triangles[i];float at=0;if(!intersect(origin,direction,t,at)||at>=distance||at>=out.distance)return;
            auto normal=Vector3::Cross(t.b-t.a,t.c-t.a);const float length=Vector3::Magnitude(normal);if(!std::isfinite(length)||length<1e-8f)return;
            normal=normal/length;if(Vector3::Dot(normal,direction)>0)normal=normal*-1.f;
            out={true,at,normal,t.owner};
        });return out;
    }
    struct probe_result {surface_hit hit;result evaluation;};
    probe_result probe(const Vector3& origin,const Vector3& direction,float distance,float budget)const {
        probe_result out;out.hit=trace(origin,direction,distance);if(!out.hit.hit)return out;
        // Evaluate only the first collider, through its farthest exit. A second
        // unrelated wall behind the door must not recolor the door's indicator.
        float exit=out.hit.distance;
        tree.walk([&](const auto& b){return ray_box(origin,direction,b,distance);},[&](uint32_t i){float at=0;const auto& t=triangles[i];if(t.owner==out.hit.owner&&intersect(origin,direction,t,at)&&at<distance)exit=std::max(exit,at);});
        out.evaluation=predict(origin,origin+direction*(exit+.01f),budget,out.hit.owner);return out;
    }
    result predict(const Vector3& origin,const Vector3& target,float max_loss,uint32_t only_owner=UINT32_MAX)const {
        result out;
        if(!projection_math::finite_position(origin)||!projection_math::finite_position(target)||!std::isfinite(max_loss)||max_loss<0||tree.nodes.empty())return out;
        const auto delta=target-origin;const float distance=Vector3::Magnitude(delta);if(!std::isfinite(distance)||distance<=.05f)return out;
        const auto direction=delta/distance;
        struct contact{uint32_t owner;float at;bool entering;};std::vector<contact> hits;hits.reserve(64);bool overflow=false;
        tree.walk([&](const auto& b){return ray_box(origin,direction,b,distance);},[&](uint32_t i){
            const auto& tri=triangles[i];if(only_owner!=UINT32_MAX&&tri.owner!=only_owner)return;float hit=0;if(!intersect(origin,direction,tri,hit)||hit>=distance-.001f)return;
            if(hits.size()>=4096){overflow=true;return;}hits.push_back({tri.owner,hit,Vector3::Dot(direction,Vector3::Cross(tri.b-tri.a,tri.c-tri.a))<0});
        });
        if(overflow){out.why=reason::contacts_overflow;return out;}out.valid=true;
        if(hits.empty()){out.clear=out.penetrable=true;out.why=reason::clear;return out;}
        const auto first=std::min_element(hits.begin(),hits.end(),[](const auto& a,const auto& b){return a.at<b.at;});
        if(first->owner>=bodies.size()){out.valid=false;out.why=reason::invalid_owner;return out;}const auto& obstacle=bodies[first->owner];out.first=first->at;out.surface=obstacle.surface;out.collider=obstacle.id;
        std::sort(hits.begin(),hits.end(),[](const auto& a,const auto& b){return a.owner==b.owner?a.at<b.at:a.owner<b.owner;});
        for(size_t i=0;i<hits.size();){size_t end=i;const auto owner=hits[i].owner;if(owner>=bodies.size()){out.valid=false;out.why=reason::invalid_owner;return out;}
            std::vector<float> crossings;std::vector<bool> entering;float previous=-1;bool ambiguous=false;
            while(end<hits.size()&&hits[end].owner==owner){if(previous<0||hits[end].at-previous>.001f){previous=hits[end].at;crossings.push_back(previous);entering.push_back(hits[end].entering);}else if(entering.back()!=hits[end].entering)ambiguous=true;++end;}
            const auto& b=bodies[owner];out.blocking_surface=b.surface;out.blocking_collider=b.id;
            if(b.surface>=materials.size()){out.why=reason::unknown_material;return out;}if(!materials[b.surface].present){out.why=reason::missing_rule;return out;}
            const auto& rule=materials[b.surface];if((rule.mode!=0&&rule.mode!=1)||rule.value<0||rule.value>1000000){out.valid=false;out.why=reason::invalid_rule;return out;}
            float thickness=0;unsigned layers=0;
            if(b.closed){if(crossings.size()%2){out.why=reason::unpaired_faces;return out;}for(size_t j=0;j<crossings.size();j+=2){thickness+=crossings[j+1]-crossings[j];++layers;}}
            else {
                if(ambiguous){out.why=reason::ambiguous_faces;return out;}
                if(rule.mode==0){
                    // SurfaceCaster.ancs (RVA 0x972B268) uses 0.01 m when the
                    // reverse cast has no hit (constant at RVA 0x19DF198).
                    // A mesh need not be globally watertight for a bullet query.
                    float entry_at=-1.f;
                    auto fallback=[&](){thickness+=.01f;++layers;++out.fallback_layers;};
                    for(size_t j=0;j<crossings.size();++j){
                        if(entering[j]){if(entry_at>=0)fallback();entry_at=crossings[j];}
                        else if(entry_at>=0){thickness+=crossings[j]-entry_at;++layers;entry_at=-1.f;}
                        else fallback();
                    }
                    if(entry_at>=0)fallback();
                }else {
                    // Entry and its outward back face charge one fixed layer.
                    unsigned entered=0;
                    for(bool entry:entering){if(entry){++layers;++entered;}else if(entered)--entered;else ++layers;}
                }
            }
            const float loss=rule.mode==1?float(rule.value)*layers:thickness*100.f*float(rule.value);
            if(!std::isfinite(loss)||loss<0){out.valid=false;out.why=reason::invalid_loss;return out;}out.loss+=loss;out.thickness+=thickness;out.layers+=layers;
            if(out.loss>max_loss){out.why=reason::budget_exceeded;return out;}i=end;
        }
        out.penetrable=out.loss<=max_loss;out.why=reason::penetrated;out.blocking_surface=255;out.blocking_collider=0;return out;
    }
};
}
