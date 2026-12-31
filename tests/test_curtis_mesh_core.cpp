#include "../src/curtis/chams_geometry.hpp"
#include <cassert>
#include <array>
int main() {
    using namespace chams_geometry;
    Mesh m;
    m.vertices.resize(4);
    m.indices={0,1,2,0,2,3};
    build_edges(m);
    assert(m.edges.size()==10);
    for(size_t i=0;i<m.edges.size();i+=2) {
        assert(m.edges[i]<4&&m.edges[i+1]<4);
        assert(m.edges[i]<m.edges[i+1]);
    }
    auto identity_matrix=identity();
    assert(potentially_visible(identity_matrix,{0,0,0}));
    assert(!potentially_visible(identity_matrix,{100,0,0}));
    assert(affine(identity_matrix));
    auto invalid=identity_matrix;invalid.m11=NAN;
    assert(!affine(invalid));
}
