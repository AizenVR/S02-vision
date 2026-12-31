#pragma once
// ARM64 No Recoil instruction sites from the supplied Nexorium reference.
// Every operation is gated by runtime build identity and exact instruction checks.
// An instruction match proves patch compatibility, not gameplay efficacy.
#include <array>
#include <cstddef>
#include <cstdint>

namespace recoil_instruction_patch {
struct Site { std::uint64_t rva; std::uint32_t original, replacement; };
struct Signature { std::uint64_t rva; std::array<std::uint32_t, 4> words; };
inline constexpr std::array<Site, 4> kSites{{
    {0x9CA30FC, 0x1E210801, 0x1E2703E1},
    {0x9CA3100, 0x1E2A0920, 0x1E2703E0},
    {0x9CA387C, 0xBD404A61, 0x1E2703E1},
    {0xA7D051C, 0xBD405C0E, 0x1E2703EE}
}};
inline constexpr std::array<Signature, 3> kSignatures{{
    {0x9CA30B0, {0xFC1D0FEA, 0x6D0123E9, 0xA9024FFE, 0xB40002A0}},
    {0x9CA3838, {0xD10103FF, 0x6D0123E9, 0xA90257FE, 0xA9034FF4}},
    {0xA7D0434, {0xD101C3FF, 0x6D013BEF, 0x6D0233ED, 0x6D032BEB}}
}};

class Group {
    std::array<bool, kSites.size()> owned_{};
public:
    bool pending() const noexcept {
        for (bool owned : owned_) if (owned) return true;
        return false;
    }
    template<class Read>
    bool signatures_match(Read&& read) const {
        for (const auto& signature : kSignatures) {
            for (std::size_t i = 0; i < signature.words.size(); ++i) {
                std::uint32_t actual = 0;
                if (!read(signature.rva + i * 4, actual) || actual != signature.words[i])
                    return false;
            }
        }
        return true;
    }
    template<class Read>
    bool installed(Read&& read) const {
        if (!pending()) return false;
        for (std::size_t i = 0; i < kSites.size(); ++i) {
            std::uint32_t actual = 0;
            if (!owned_[i] || !read(kSites[i].rva, actual) ||
                actual != kSites[i].replacement) return false;
        }
        return true;
    }
    template<class Read, class Write>
    bool restore(Read&& read, Write&& write) {
        bool ok = true;
        for (std::size_t i = 0; i < kSites.size(); ++i) {
            if (!owned_[i]) continue;
            std::uint32_t actual = 0;
            if (!read(kSites[i].rva, actual)) { ok = false; continue; }
            if (actual == kSites[i].original) { owned_[i] = false; continue; }
            // Unknown third-party patch: do not overwrite it, and retain the
            // restoration debt so future attempts cannot apply new patches.
            if (actual != kSites[i].replacement) { ok = false; continue; }
            if (!write(kSites[i].rva, kSites[i].original) ||
                !read(kSites[i].rva, actual) || actual != kSites[i].original) {
                ok = false;
                continue;
            }
            owned_[i] = false;
        }
        return ok && !pending();
    }
    template<class Read, class Write>
    bool apply(Read&& read, Write&& write) {
        if (pending()) return installed(read);
        if (!signatures_match(read)) return false;
        for (const auto& site : kSites) {
            std::uint32_t current = 0;
            if (!read(site.rva, current) || current != site.original) return false;
        }
        for (std::size_t i = 0; i < kSites.size(); ++i) {
            // Record the potential write before issuing it; if verification
            // fails, rollback re-reads memory and restores only our exact word.
            owned_[i] = true;
            if (!write(kSites[i].rva, kSites[i].replacement)) {
                restore(read, write);
                return false;
            }
            std::uint32_t check = 0;
            if (!read(kSites[i].rva, check) || check != kSites[i].replacement) {
                restore(read, write);
                return false;
            }
        }
        return installed(read);
    }
};
}  // namespace recoil_instruction_patch
