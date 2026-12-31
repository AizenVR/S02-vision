#include "../src/func/external_chams_mesh.hpp"
#include <cassert>
int main() {
    rig_snapshot::Pose pose{};
    for(int id: {0,7,8,9,10,54}) pose.valid[id]=true;
    pose.points[0]={0.f,0.f,0.f};
    pose.points[7]={0.f,.3f,0.f};
    pose.points[8]={0.f,.7f,0.f};
    pose.points[54]={0.f,.95f,0.f};
    pose.points[9]={0.f,1.15f,0.f};
    pose.points[10]={0.f,1.3f,0.f};
    const auto mesh=vision_chams_mesh::build(pose);
    assert(!mesh.empty());
    bool head_top=false;
    for (const auto& tri:mesh) {
        assert(vision_chams_mesh::finite(tri.a));
        assert(vision_chams_mesh::finite(tri.normal));
        if(tri.a.y>1.36f||tri.b.y>1.36f||tri.c.y>1.36f)head_top=true;
    }
    assert(head_top);
    pose.valid[10]=false;
    const auto headless=vision_chams_mesh::build(pose);
    assert(headless.size()<mesh.size());
}
