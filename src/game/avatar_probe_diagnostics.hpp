#pragma once
// Privacy-preserving counters for read-only profile and image diagnostics.
// Counts represent object encounters in the incremental scanner, not unique
// players: a subsequent heap pass can revisit the same object.
#include <cstdint>
namespace avatar_probe_diagnostics {
enum class ProfileResult : uint8_t { Accepted, InvalidActor, InvalidAccount, InvalidAvatar, Conflict, Suppressed };
enum class ImageResult : uint8_t { Accepted, InvalidId, MissingData, InvalidLength, ReadFailure, InvalidHeader, Full };
struct Counters {
    uint64_t profile_candidates = 0, profile_accepted = 0;
    uint64_t bad_actor = 0, bad_account = 0, bad_avatar = 0, conflicts = 0, suppressed = 0;
    uint64_t image_candidates = 0, image_accepted = 0;
    uint64_t bad_id = 0, no_data = 0, bad_length = 0, read_failure = 0, bad_header = 0, capacity = 0;
    uint64_t match_candidates = 0, match_uid = 0, match_avatar_pointer = 0, match_avatar_id = 0;
    void profile(ProfileResult r) {
        ++profile_candidates;
        switch (r) {
        case ProfileResult::Accepted: ++profile_accepted; break;
        case ProfileResult::InvalidActor: ++bad_actor; break;
        case ProfileResult::InvalidAccount: ++bad_account; break;
        case ProfileResult::InvalidAvatar: ++bad_avatar; break;
        case ProfileResult::Conflict: ++conflicts; break;
        case ProfileResult::Suppressed: ++suppressed; break;
        }
    }
    void image(ImageResult r) {
        ++image_candidates;
        switch (r) {
        case ImageResult::Accepted: ++image_accepted; break;
        case ImageResult::InvalidId: ++bad_id; break;
        case ImageResult::MissingData: ++no_data; break;
        case ImageResult::InvalidLength: ++bad_length; break;
        case ImageResult::ReadFailure: ++read_failure; break;
        case ImageResult::InvalidHeader: ++bad_header; break;
        case ImageResult::Full: ++capacity; break;
        }
    }
};
} // namespace avatar_probe_diagnostics
