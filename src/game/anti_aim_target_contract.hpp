#pragma once
// Serializer offsets and instruction prologues verified against the supplied
// ARM64 libunity.so (SHA-256 in kNativeFileSha256, GNU build-id
// 69815f2befe135c2). Verification proves site identity, not hook safety or
// ABI correctness; this module does not install any game hooks.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace anti_aim_target {
inline constexpr std::string_view kOffsetsFileSha256 =
    "6035598ddcf174f6dde2f896baaf02e1e928830ff1444afcb77848532e424608";
inline constexpr std::string_view kNativeFileSha256 =
    "ba0966976204fa3f7a2755c9588d32299fe7eb794b712c9f1a444e046cbe7c13";
// libunity.so RVAs, not memory addresses or file offsets.
inline constexpr uint64_t kWriteRva = 0x800A3D4ULL;    // chd::Write
inline constexpr uint64_t kCompressRva = 0x7FFC6F4ULL; // hzi::Compress
inline constexpr uint32_t kLookOffset = 0x1CU;        // ubz.smjk: Nullable<Vector2>
inline constexpr uint32_t kMovementOffset = 0x28U;    // ubz.vmvd: Vector2
// These prologues were verified against the supplied native ELF RX segment.
inline constexpr std::array<uint32_t, 4> kReferenceWritePrologue{
    0xD10243FF, 0x6D0423E9, 0xF9002BFE, 0xA9065FF8};
inline constexpr std::array<uint32_t, 4> kReferenceCompressPrologue{
    0xD10303FF, 0x6D042BEB, 0x6D0523E9, 0xA9067BFD};

// Caller must validate the matching build identity and live executable
// bytes; matching on-disk bytes alone do not guarantee runtime behavior.
enum class Evidence : uint8_t {
    UnmatchedBuild, InvalidBase, Unreadable, MismatchedInstructions, SignaturesMatch
};
using Read = bool (*)(void*, uint64_t, void*, std::size_t);
// Read-only check of the two target function entry points. This does not
// prove the calling convention or make it safe to install an inline hook.
inline Evidence check_signatures(uint64_t module_load_bias,
                                 Read read, void* context) noexcept {
    if (!module_load_bias || module_load_bias > UINT64_MAX - kWriteRva ||
        module_load_bias > UINT64_MAX - kCompressRva) return Evidence::InvalidBase;
    if (!read) return Evidence::Unreadable;
    uint32_t write[4]{}, compress[4]{};
    if (!read(context, module_load_bias + kWriteRva, write, sizeof(write)) ||
        !read(context, module_load_bias + kCompressRva, compress, sizeof(compress)))
        return Evidence::Unreadable;
    if (std::memcmp(write, kReferenceWritePrologue.data(), sizeof(write)) ||
        std::memcmp(compress, kReferenceCompressPrologue.data(), sizeof(compress)))
        return Evidence::MismatchedInstructions;
    return Evidence::SignaturesMatch;
}
inline Evidence check(std::string_view native_sha256,
                      uint64_t module_load_bias,
                      Read read, void* context) noexcept {
    if (native_sha256 != kNativeFileSha256) return Evidence::UnmatchedBuild;
    return check_signatures(module_load_bias, read, context);
}
}  // namespace anti_aim_target
