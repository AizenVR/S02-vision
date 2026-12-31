#pragma once
#include <cstdint>
// Extracted from user-supplied offsets.hpp, Standoff 2 1.1.0 ARM64.
// Source SHA-256: 4a60304e00c810a3ad2d6d0f8bf690a5432fd3028b6ae5c1fe8f02f844b60557
// The generic SerializableDictionaryBase fields in the dump are zero; no
// concrete m_dict field offset or Dictionary version offset is established.
// Generic dictionary offsets below are ARM64 layout hypotheses, not dump-confirmed.
namespace skeleton110 {
inline constexpr std::uintptr_t kBindingsType = 0xCD1FA60;
inline constexpr std::uintptr_t kBonesType = 0xCD1F430;
inline constexpr std::uintptr_t kTransformType = 0xCD2BB30;
inline constexpr std::uintptr_t kBonesField = 0x20;
inline constexpr std::uintptr_t kModelType = 0xCD2DDE8;
inline constexpr std::uintptr_t kModelBindingCandidate = 0x30;
inline constexpr std::uintptr_t kModelTransformCandidate = 0x20;
inline constexpr std::uintptr_t kEntries = 0x18;
inline constexpr std::uintptr_t kCount = 0x20;
inline constexpr std::uintptr_t kEntryStride = 0x18;
inline constexpr std::uintptr_t kEntryKey = 0x8;
inline constexpr std::uintptr_t kEntryValue = 0x10;
inline constexpr std::uintptr_t kArrayLength = 0x18;
inline constexpr std::uintptr_t kArrayData = 0x20;
}
