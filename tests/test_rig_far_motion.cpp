#include "../src/func/rig_motion_diagnostic.hpp"
#include "../src/func/rig_render_policy.hpp"
#include <cassert>
int main(){
  rig_snapshot::Pose p{},q{};
  p.valid[10]=q.valid[10]=true;
  p.points[10]={1,2,3}; q.points[10]={1,2,3};
  Vector3 zero{0,0,0};
  assert(!rig_motion_diagnostic::changed(p,zero,q,zero));
  q.points[10]={1.1f,2.f,3.f};
  assert(rig_motion_diagnostic::changed(p,zero,q,zero));
  q.points[10]={2.f,2.f,3.f};
  assert(!rig_motion_diagnostic::changed(p,zero,q,Vector3{1,0,0}));
  assert(rig_render_policy::next_interval(40)==60);
  assert(rig_render_policy::kWorkBudgetMs==12);
}
