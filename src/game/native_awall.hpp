
// ================================================================================
// Powered by @imguisource_bot | Channels: @ImGui_Source_FIXNEY, @il2cpp_src
// ================================================================================

#pragma once
#include "awall_geometry.hpp"
#include "map_detection.hpp"
#include <memory>
#include <string>
namespace native_awall {
struct context {
    int pid=-1;uint64_t base=0,world=0;map_detection::scene_snapshot scene;uint64_t epoch=0;bool need_rules=true;
    bool operator==(const context& b)const{return pid==b.pid&&base==b.base&&world==b.world&&scene==b.scene&&epoch==b.epoch&&need_rules==b.need_rules;}
};
struct information {
    bool ready=false,reading=false,rules_ready=false;size_t colliders=0,triangles=0,unknown_materials=0,unsupported=0;uint64_t revision=0;float read_ms=0;
    std::string scene,status="Live Autowall disabled";
};
struct capture {std::shared_ptr<awall_geometry::graph> geometry;information info;context identity;uint64_t config=0;};
capture collect(const context& identity,uint64_t config=0);
void tick(bool enabled,const context& identity);
void pause();
information info();
bool ready(uint64_t world);
uint64_t revision();
float closest(uint64_t world,const Vector3& origin,const Vector3& direction,float distance);
awall_geometry::surface_hit trace(uint64_t world,const Vector3& origin,const Vector3& direction,float distance);
awall_geometry::graph::probe_result probe(uint64_t world,const Vector3& origin,const Vector3& direction,float distance,float budget);
awall_geometry::result predict(uint64_t world,const Vector3& origin,const Vector3& target,float max_loss);
}
