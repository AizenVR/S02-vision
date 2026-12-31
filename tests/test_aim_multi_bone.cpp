#include "../src/func/aim_multi_bone.hpp"
#include <cassert>
#include <cmath>
int main() {
    using namespace aim_multi_bone;
    assert(sanitize(0)==1);
    assert(sanitize(0xFFFF)==kAll);
    assert(selected(1,0));
    assert(!selected(1,1));
    assert(toggle(1,0)==1); // Cannot disable the last body region
    assert(toggle(1,2)==5);
    assert(selected(5,0) && selected(5,2) && !selected(5,1));
    assert(first(12)==2);
    assert(toggle(15,3)==7);
    assert(toggle(7,-1)==7);
    assert(kCount==16 && kAll==65535);
    assert(selected(1<<15,15));
    assert(toggle(1<<15,15)==(1<<15));
    assert(first(1<<14)==14);
    Pick best{};
    assert(preferable({0,8.f,true},best));
    best={0,8.f,true};
    assert(preferable({1,4.f,false},best)); // nearest crosshair, not head-only
    best={1,4.f,false};
    assert(!preferable({2,9.f,true},best));
    assert(preferable({2,4.f,true},best)); // exact tie takes precedence
    assert(!preferable({3,NAN,true},best));
    assert(!preferable({3,-5.f,true},best));
    return 0;
}
