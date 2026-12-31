#pragma once

// Match a remote AArch64 ELF by its actual GNU build-id, not by a nearby
// memory word that happens to resemble an IL2CPP TypeInfo pointer.
// Reader: bool(uint64_t address, void* destination, size_t bytes).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <elf.h>
#include <limits>
#include <vector>

namespace elf_build_id_probe {

inline int hex_digit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

inline bool hex_prefix_matches(const std::uint8_t* actual, std::size_t actual_bytes,
                               const char* expected) {
    if (!actual || !expected) return false;
    std::size_t digits = 0;
    while (expected[digits]) {
        if (hex_digit(expected[digits]) < 0) return false;
        ++digits;
        if (digits > 128) return false;
    }
    if (!digits || (digits & 1) || actual_bytes < digits / 2) return false;
    for (std::size_t i = 0; i < digits; i += 2) {
        const auto byte = (hex_digit(expected[i]) << 4) | hex_digit(expected[i + 1]);
        if (actual[i / 2] != static_cast<std::uint8_t>(byte)) return false;
    }
    return true;
}

inline std::size_t align4(std::size_t n) { return (n + 3u) & ~std::size_t(3u); }

template<class Reader>
bool matches(std::uint64_t base, const char* expected_id, Reader&& read,
             char* observed_id = nullptr, std::size_t observed_capacity = 0) {
    if (base < 0x1000 || !expected_id) return false;
    Elf64_Ehdr eh{};
    if (!read(base, &eh, sizeof(eh)) ||
        std::memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 ||
        eh.e_ident[EI_CLASS] != ELFCLASS64 ||
        eh.e_ident[EI_DATA] != ELFDATA2LSB ||
        eh.e_machine != EM_AARCH64 || eh.e_type != ET_DYN ||
        eh.e_phnum == 0 || eh.e_phnum > 64 ||
        eh.e_phentsize != sizeof(Elf64_Phdr) ||
        eh.e_phoff < sizeof(Elf64_Ehdr) || eh.e_phoff > 65536)
        return false;

    for (std::uint16_t i = 0; i < eh.e_phnum; ++i) {
        const auto off = eh.e_phoff + std::uint64_t(i) * sizeof(Elf64_Phdr);
        if (off > std::numeric_limits<std::uint64_t>::max() - base) return false;
        Elf64_Phdr ph{};
        if (!read(base + off, &ph, sizeof(ph))) return false;
        if (ph.p_type != PT_NOTE || ph.p_filesz < sizeof(Elf64_Nhdr) ||
            ph.p_filesz > 65536 || ph.p_vaddr > (1ULL << 32) ||
            ph.p_vaddr > std::numeric_limits<std::uint64_t>::max() - base)
            continue;
        std::vector<std::uint8_t> data(static_cast<std::size_t>(ph.p_filesz));
        if (!read(base + ph.p_vaddr, data.data(), data.size())) continue;
        std::size_t pos = 0;
        while (data.size() - pos >= sizeof(Elf64_Nhdr)) {
            Elf64_Nhdr note{};
            std::memcpy(&note, data.data() + pos, sizeof(note));
            pos += sizeof(note);
            if (note.n_namesz > 65536 || note.n_descsz > 65536) break;
            const std::size_t namesz = align4(note.n_namesz);
            const std::size_t descsz = align4(note.n_descsz);
            if (namesz > data.size() - pos) break;
            const auto* name = data.data() + pos;
            pos += namesz;
            if (descsz > data.size() - pos) break;
            const auto* desc = data.data() + pos;
            pos += descsz;
            if (note.n_type == NT_GNU_BUILD_ID && note.n_namesz == 4 &&
                std::memcmp(name, "GNU", 4) == 0) {
                if (observed_id && note.n_descsz <= 64 &&
                    observed_capacity > std::size_t(note.n_descsz) * 2) {
                    constexpr char hex[] = "0123456789abcdef";
                    for (std::size_t j = 0; j < note.n_descsz; ++j) {
                        observed_id[2 * j] = hex[desc[j] >> 4];
                        observed_id[2 * j + 1] = hex[desc[j] & 15];
                    }
                    observed_id[2 * note.n_descsz] = '\0';
                }
                if (hex_prefix_matches(desc, note.n_descsz, expected_id)) return true;
            }
        }
    }
    return false;
}

} // namespace elf_build_id_probe
