#include "native_peeker.hpp"
#include "native_movement.hpp"
#include "peeker_core.hpp"
#include "visuals.hpp"
#include "../ui/theme/theme.hpp"
#include "../game/player.hpp"
#include "../game/external_map_raycast.hpp"
#include "../other/diag.hpp"
#include "../ui/cfg.hpp"
#include "../ui/bar.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <vector>

namespace native_peeker {
namespace {
peeker_core::state live;
const char* message="Desativado";
long long last_report_ms=0;
void report(const char* next,bool active=false,unsigned targets=0) {
    const long long now=diag::now_ms();
    const bool changed=std::strcmp(message,next)!=0;
    message=next;
    if(changed || (active && now-last_report_ms>=3000)) {
        last_report_ms=now;
        diag::log("PEEKER","state=%s active=%d targets=%u",message,int(active),targets);
    }
}
int last_pid=-1;
uint64_t last_local=0;
uint64_t last_world=0;
uint32_t last_identity=0;

bool finite(Vector3 p) {
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z) &&
           std::fabs(p.x)<100000.f&&std::fabs(p.y)<100000.f&&std::fabs(p.z)<100000.f;
}
al_external_raycast::Vec convert(Vector3 p) {return {p.x,p.y,p.z};}
al_external_raycast::Result trace(Vector3 a,Vector3 b) {
    return al_external_raycast::client().query(convert(a),convert(b));
}
bool walk(Vector3 from, Vector3 to) {
    if (!finite(from)||!finite(to)||std::fabs(from.y-to.y)>.35f) return false;
    Vector3 delta=to-from;
    delta.y=0;
    const float distance=Vector3::Magnitude(delta);
    if (!std::isfinite(distance)||distance>2.5f) return false;
    if (distance>=.02f) {
        const Vector3 side={-delta.z/distance,0,delta.x/distance};
        for (float height : {.25f,.9f,1.45f})
            for (float lateral : {-.22f,0.f,.22f}) {
                const Vector3 offset=Vector3(0,height,0)+side*lateral;
                if (trace(from+offset,to+offset)!=al_external_raycast::Result::Visible)
                    return false;
            }
    }
    // Test for an obstacle under the destination. Missing floor data fails closed.
    return trace(to+Vector3(0,.35f,0),to+Vector3(0,-.75f,0)) ==
           al_external_raycast::Result::Blocked;
}
float hit(Vector3 from, Vector3 target) {
    if (!finite(from)||!finite(target)) return FLT_MAX;
    return trace(from,target)==al_external_raycast::Result::Visible?0.f:FLT_MAX;
}
bool hold_button() {
    const ImGuiIO& io=ImGui::GetIO();
    if (io.DisplaySize.x<100.f||io.DisplaySize.y<100.f) return false;
    const float diameter=std::clamp(io.DisplaySize.y*.09f,64.f,94.f);
    const ImVec2 origin{io.DisplaySize.x*.16f-diameter*.5f,
                        io.DisplaySize.y*.65f-diameter*.5f};
    ImGui::SetNextWindowPos(origin,ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(diameter,diameter),ImGuiCond_Always);
    const ImGuiWindowFlags flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|
        ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|
        ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoBackground;
    const bool visible=ImGui::Begin("##VISION-peek",nullptr,flags);
    bool held=false;
    if (visible) {
        ImDrawList* dl=ImGui::GetWindowDrawList();
        const ImVec2 center{origin.x+diameter*.5f,origin.y+diameter*.5f};
        dl->AddCircleFilled(center,diameter*.48f,IM_COL32(18,18,20,190),32);
        dl->AddCircle(center,diameter*.48f,IM_COL32(224,33,44,225),32,2.f);
        const ImVec2 label=ImGui::CalcTextSize("PEEK");
        dl->AddText(ImVec2(center.x-label.x*.5f,center.y-label.y*.5f),
                    IM_COL32(255,245,245,255),"PEEK");
        ImGui::InvisibleButton("##peek-hold",ImVec2(diameter,diameter));
        held=ImGui::IsItemActive();
    }
    ImGui::End();
    return held;
}
} // namespace
void pause() noexcept {
    live.reset();
    native_movement::set_peek({});
    report("Desativado");
}
void tick(uint64_t local) noexcept {
    if (!cfg::peeker::enabled) {pause();return;}
    if (!local || player::health(local)<=0 || ui::bar::g_open) {
        live.reset();
        native_movement::set_peek({});
        report(!local ? "Aguardando jogador local" :
               ui::bar::g_open ? "Aguardando fechamento do menu" :
               "Aguardando jogador vivo");
        return;
    }
    const auto& collision=al_external_raycast::client();
    if (collision.state()!=al_external_raycast::State::Ready) {
        live.reset();native_movement::set_peek({});
        report("Aguardando geometria do mapa");
        return;
    }
    const bool pressed=hold_button();
    if (!visuals::camera_valid()) {
        live.reset();native_movement::set_peek({});
        report("Câmera indisponível");return;
    }
    const uint64_t world=rpm<uint64_t>(local+v100::player_world);
    const uint32_t id=rpm<uint32_t>(local+v100::net_object_id);
    if (proc::pid!=last_pid || local!=last_local || world!=last_world || id!=last_identity) {
        live.reset();
        last_pid=proc::pid;last_local=local;last_world=world;last_identity=id;
    }
    const Vector3 pos=visuals::local_position();
    const matrix& camera=visuals::view_matrix();
    const Vector3 right(camera.m11,camera.m21,camera.m31);
    if (!finite(pos)||!finite(right) || !world || !id) {
        native_movement::set_peek({});report("Posição do jogador indisponível");return;
    }
    std::vector<peeker_core::target> targets;
    targets.reserve(16);
    const long long now=diag::now_ms();
    for (const auto& enemy : visuals::enemies()) {
        if (targets.size()==16) break;
        if (!enemy.object || !enemy.net_id || enemy.health<=0 ||
            enemy.sampled_at_ms<=0 || now-enemy.sampled_at_ms>250 ||
            !finite(enemy.position)) continue;
        targets.push_back({enemy.net_id,enemy.position+Vector3(0,1.3f,0),{}});
    }
    const Vector3 eye=pos+Vector3(0,1.55f,0);
    const Vector3 direction=live.update(now,world,id,pressed,false,false,pos,eye,right,targets,
        cfg::peeker::distance,cfg::peeker::hold_ms,walk,hit,cfg::peeker::repeat,
        cfg::peeker::delay_ms);
    const bool active=live.stage==peeker_core::phase::outbound ||
                      live.stage==peeker_core::phase::returning ||
                      live.stage==peeker_core::phase::holding;
    native_movement::set_peek({active,direction.x,direction.z});
    report(live.label(),active,static_cast<unsigned>(targets.size()));
}
const char* status() noexcept{return message;}
} // namespace native_peeker
