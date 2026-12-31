#include "external_chams.hpp"
#include "external_chams_mesh.hpp"
#include "curtis_chams.hpp"
#include "visuals.hpp"
#include "../game/math.hpp"
#include "../ui/cfg.hpp"
#include "../other/diag.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace vision_external_chams {
namespace {
struct Face { ImVec2 a{},b{},c{}; float depth{},brightness{}; };
std::vector<Face> faces;
long long last_diagnostic{};
int current_pid=-1;
uint64_t current_lib{},current_epoch{};
void clear() {faces.clear();current_pid=-1;current_lib=current_epoch=0;}
float clamp01(float x) {return std::clamp(x,0.f,1.f);}
ImU32 color(float brightness,float alpha) {
    const auto& c=cfg::chams::color;
    auto rgba=[&](float a) {return static_cast<int>(std::lround(255.f*clamp01(a)));};
    return IM_COL32(rgba(c.x*brightness),rgba(c.y*brightness),rgba(c.z*brightness),rgba(alpha));
}
void collect(const vision_chams_mesh::Triangle& tri,const matrix& view,const matrix& proj) {
    ImVec2 pa,pb,pc;
    if (!world_to_screen(tri.a,view,proj,pa) ||
        !world_to_screen(tri.b,view,proj,pb) ||
        !world_to_screen(tri.c,view,proj,pc)) return;
    const Vector4 a=matrix_multiply(view,{tri.a.x,tri.a.y,tri.a.z,1.f});
    const Vector4 b=matrix_multiply(view,{tri.b.x,tri.b.y,tri.b.z,1.f});
    const Vector4 c=matrix_multiply(view,{tri.c.x,tri.c.y,tri.c.z,1.f});
    const float depth=(a.z+b.z+c.z)/3.f;
    const float brightness=.35f+.65f*std::fabs(tri.normal.x*.30f+tri.normal.y*.75f+tri.normal.z*.58f);
    if (!std::isfinite(depth)) return;
    faces.push_back({pa,pb,pc,depth,clamp01(brightness)});
}
} // namespace
void pause() {vision_curtis_chams::pause();clear();}
void shutdown() {vision_curtis_chams::shutdown();clear();faces.shrink_to_fit();}
void draw() {
    if (!cfg::chams::enabled||cfg::chams::opacity<=0||
        proc::pid<=0||!proc::lib||!visuals::camera_valid()||
        !visuals::camera_matrices_direct()||visuals::gameplay_paused()) {clear();return;}
    if (current_pid!=proc::pid||current_lib!=proc::lib||
        current_epoch!=memv2::engine().epoch()) {
        clear(); current_pid=proc::pid;current_lib=proc::lib;
        current_epoch=memv2::engine().epoch();
    }
    // Curtis is the primary implementation: use its exact remote SkinnedMesh
    // geometry, GL skinning shaders, VAO/VBO cache and FBO rendering. Only when
    // the mesh cannot be acquired, use the VISION pose-cylinder fallback.
    vision_curtis_chams::begin_frame();
    std::vector<vision_curtis_chams::Target> targets;
    const long long chams_now=diag::now_ms();
    for(const auto& actor:visuals::enemies()) {
        if(actor.object && actor.net_id && actor.health>0 &&
           actor.sampled_at_ms>0 && chams_now>=actor.sampled_at_ms &&
           chams_now-actor.sampled_at_ms<=250 && actor.distance<=cfg::chams::range)
            targets.push_back({actor.object,actor.net_id,actor.position,false});
    }
    if (!targets.empty()) {
        const uint64_t local=visuals::local_player_address();
        const uint64_t world=local?rpm<uint64_t>(local+v100::player_world):0;
        if (obj_ptr(world))
            vision_curtis_chams::draw(targets,g_sw,g_sh,world);
        if(vision_curtis_chams::diagnostics.drawn>0) return;
    }
    faces.clear();
    const matrix view=visuals::view_matrix(), proj=visuals::proj_matrix();
    const long long now=diag::now_ms();
    const auto& actors=visuals::enemies();
    int count=0;
    for(const auto& actor:actors) {
        if(count>=8 || actor.health<=0 || actor.distance>cfg::chams::range||
            actor.sampled_at_ms<=0 || now<actor.sampled_at_ms ||
            now-actor.sampled_at_ms>250)continue;
        rig_snapshot::Pose pose{};
        long long first_stamp=0;
        for(int id=0;id<rig_snapshot::kBoneCount;++id) {
            if(!rig_snapshot::wanted(id))continue;
            long long stamp=0;
            if(visuals::rig_bone(actor,id,pose.points[id],&stamp)) {
                if(first_stamp && stamp!=first_stamp) {pose={};break;}
                first_stamp=stamp;pose.valid[id]=true;
            }
        }
        if(!first_stamp)continue;
        pose.sampled_ms=first_stamp;
        if(now-first_stamp>350)continue;
        auto mesh=vision_chams_mesh::build(pose);
        if(mesh.empty())continue;
        ++count;
        for(const auto& triangle:mesh)if(faces.size()<6000)collect(triangle,view,proj);
    }
    std::sort(faces.begin(),faces.end(),[](const auto& a,const auto& b){return a.depth<b.depth;});
    ImDrawList* list=ImGui::GetBackgroundDrawList();
    const float opacity=clamp01(cfg::chams::opacity*.01f*cfg::chams::color.w);
    const int style=std::clamp(cfg::chams::style,0,3);
    for(const auto& face:faces) {
        const float shade=style==1?face.brightness:1.f;
        const auto fill=color(shade,opacity);
        if(style==2) {
            const ImU32 glow=color(.7f,opacity*.27f);
            list->AddTriangle(face.a,face.b,face.c,glow,2.5f);
        }
        if(style==3)list->AddTriangle(face.a,face.b,face.c,fill,1.1f);
        else list->AddTriangleFilled(face.a,face.b,face.c,fill);
    }
    if(diag::every(last_diagnostic,5000))
        diag::log("CHAMS", "external_mesh=1 actors=%d faces=%zu style=%d",count,faces.size(),style);
}
} // namespace vision_external_chams
