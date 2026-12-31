#include "../src/func/aim_worker.hpp"
#include "../src/func/external_chams_mesh.hpp"
#include "../src/func/curtis_shot_core.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main() {
    using namespace vibehack_aim;
    vision_aim_worker::Request r{};
    r.pid=123;r.base=0x10000;r.epoch=1;r.local=0x20000;r.local_id=42;
    r.camera=0x30000;r.sample=2;r.submitted_ms=100;
    r.eye={0,0,0};r.forward={0,0,1};r.elapsed_seconds=.016f;r.smooth_ms=0;
    r.mode={0,100.f,100.f};
    r.candidates={ {0x40000,1,{1,0,10},30.f,10.f,90,true},
                   {0x50000,2,{0,0,10},5.f,10.f,80,true} };
    auto aim=vision_aim_worker::calculate(r);
    assert(aim.found && aim.target.id==2 && aim.solution.valid);
    r.sticky=true;r.locked_id=1;
    aim=vision_aim_worker::calculate(r);
    assert(aim.found && aim.target.id==1);
    r.candidates.clear();assert(!vision_aim_worker::calculate(r).found);
    r.candidates={{0x40000,1,{1,0,10},30.f,10.f,90,true}};
    r.pid=-1;assert(!vision_aim_worker::calculate(r).found);

    rig_snapshot::Pose pose{};
    for(int id: {0,7,8,9,10,54}){pose.valid[id]=true;pose.points[id]={0,float(id)*.13f,0};}
    // Distinct nondegenerate central bones yield a real 3D tube mesh.
    pose.points[0]={0,0,0};pose.points[7]={0,.3f,0};pose.points[8]={0,.7f,0};
    pose.points[54]={0,.95f,0};pose.points[9]={0,1.15f,0};pose.points[10]={0,1.3f,0};
    auto mesh=vision_chams_mesh::build(pose);
    assert(!mesh.empty() && mesh.size()<2048);
    for(const auto& t:mesh)assert(vision_chams_mesh::finite(t.a)&&vision_chams_mesh::finite(t.normal));
    rig_snapshot::Pose invalid{};assert(vision_chams_mesh::build(invalid).empty());

    vision_shot_pair::Snapshot shot{};
    shot.pid=123;shot.base=0x10000;shot.epoch=1;shot.command=0x60000;
    shot.generator=0x70000;shot.token=4;shot.sampled_ms=100;
    shot.original={{0,0,0},{0,0,1}};shot.source_rotation={0,0,0,1};
    auto pair=vision_shot_pair::plan(shot,{0,0,10});
    assert(pair.valid && std::fabs(pair.ray.direction.z-1.f)<1e-4f);
    pair=vision_shot_pair::plan(shot,{10,0,10});
    assert(pair.valid && pair.ray.direction.x>.6f);
    shot.epoch=0;assert(!vision_shot_pair::plan(shot,{10,0,10}).valid);
    vision_shot_pair::GeneratorEvidence absent{};
    struct Capture:vision_shot_pair::Action{
       bool invoked{};
       bool apply_pair(const vision_shot_pair::Snapshot&,const vision_shot_pair::Pair&)override{
          invoked=true;return true;
       }
    } action;
    shot.epoch=1;
    assert(!vision_shot_pair::execute(action,absent,shot,pair)&&!action.invoked);
    absent={true,true,true,true,true};
    assert(vision_shot_pair::execute(action,absent,shot,pair)&&action.invoked);
    std::cout<<"PASS: independent aim, 3D rig mesh, shot pair contract\n";
}
