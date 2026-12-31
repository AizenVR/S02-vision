#pragma once

// The supplied ESP discovers nicknames via a component-owner link. An exact
// actor match is stronger than that component-local link alone. Generic text
// fields never establish identity, regardless of how often they repeat.
namespace nickname_link_policy {
inline bool trusted(bool actor_matched, bool direct_owner_link,
                    unsigned stable_reads) {
    return actor_matched || (direct_owner_link && stable_reads >= 3);
}
}
