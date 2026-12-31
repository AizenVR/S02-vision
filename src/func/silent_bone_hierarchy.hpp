#pragma once
// Pure, bounded Transform-index hierarchy helpers. Parent indices are not
// semantic bone labels: a geometrically plausible chain must still be found.
#include <cstddef>
#include <vector>

namespace silent_bone_hierarchy {

inline std::vector<int> ancestors(const std::vector<int>& parents, int initial,
                                  int max_climbs = 5) {
    std::vector<int> result;
    if (initial < 0 || initial >= int(parents.size()) || max_climbs < 0) return result;
    int current = initial;
    for (int i = 0; i <= max_climbs; ++i) {
        if (current < 0 || current >= int(parents.size())) break;
        bool repeated = false;
        for (int existing : result) if (existing == current) { repeated = true; break; }
        if (repeated) break;  // corrupted parent graph, including cycles
        result.push_back(current);
        const int parent = parents[size_t(current)];
        if (parent < 0 || parent == current) break;
        current = parent;
    }
    return result;
}

// `first`/`children` is a CSR adjacency list over the same Transform indices.
// Reject a huge subtree instead of accidentally traversing the Unity scene
// root and mixing joints belonging to separate players.
inline bool descendants(const std::vector<int>& first,
                        const std::vector<int>& children,
                        int root, size_t limit, std::vector<int>& out) {
    out.clear();
    if (root < 0 || limit == 0 || size_t(root + 1) >= first.size()) return false;
    out.push_back(root);
    for (size_t i = 0; i < out.size(); ++i) {
        const int node = out[i];
        if (node < 0 || size_t(node + 1) >= first.size()) { out.clear(); return false; }
        const int begin = first[size_t(node)];
        const int end = first[size_t(node) + 1];
        if (begin < 0 || end < begin || size_t(end) > children.size() ||
            size_t(end - begin) > limit - out.size()) { out.clear(); return false; }
        for (int j = begin; j < end; ++j) out.push_back(children[size_t(j)]);
    }
    return true;
}
} // namespace silent_bone_hierarchy
