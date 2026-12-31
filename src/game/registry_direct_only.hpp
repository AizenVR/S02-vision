#pragma once
// Registry discovery policy. Only pre-existing, verified references are accepted.
// Acquisition order is deterministic; there is no scan or inferred address fallback.
#include <cstdint>

namespace registry_direct_only {

enum class Source : uint8_t { None, Live, StaticMetadata, WorldAnchor, ResumeHint };
struct Result { Source source{Source::None}; uint64_t registry{}; };

inline const char* source_name(Source source) {
    switch (source) {
        case Source::Live: return "live";
        case Source::StaticMetadata: return "static_metadata";
        case Source::WorldAnchor: return "world_anchor";
        case Source::ResumeHint: return "resume_hint";
        default: return "none";
    }
}

template<class StaticRoot, class WorldAnchor, class Validate>
Result resolve(uint64_t current, StaticRoot&& static_root,
               WorldAnchor&& world_anchor, uint64_t resume_hint,
               Validate&& validate) {
    if (current && validate(current)) return {Source::Live, current};
    const uint64_t root = static_root();
    if (root && validate(root)) return {Source::StaticMetadata, root};
    const uint64_t anchored = world_anchor();
    if (anchored && validate(anchored)) return {Source::WorldAnchor, anchored};
    if (resume_hint && validate(resume_hint)) return {Source::ResumeHint, resume_hint};
    return {};
}

}  // namespace registry_direct_only
