#include "../src/func/skeleton_head_ring.hpp"
#include <cassert>
#include <cmath>
int main() {
    using namespace skeleton_head_ring;
    auto near = outline(500,200,500,220,1000,1000);
    assert(near.valid && std::fabs(near.radius-22.4f)<1e-3f);
    auto far = outline(500,200,500,201,1000,1000);
    assert(far.valid && far.radius==5.f);
    assert(!outline(NAN,200,500,220,1000,1000).valid);
    assert(!outline(1500,200,500,220,1000,1000).valid);
    assert(!outline(500,200,500,200,1000,1000).valid);
}
