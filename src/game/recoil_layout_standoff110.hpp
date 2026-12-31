#pragma once
// Typed field layout from user-provided Standoff 2 1.1.0 dump.cs and offsets.hpp.
// This does NOT identify a live object or authorize writes. The old Nexura
// AimPunch/recoil-controller offsets do NOT describe this value-type layout.
#include <cstddef>
#include "offsets_authoritative_110.hpp"
#include <array>
#include <cstdint>

namespace recoil110 {
struct Vec2 { float x, y; };
struct RecoilState {
    float progress;              // +0x00
    float previous_progress;     // +0x04
    Vec2 previous_actual_point;  // +0x08
    Vec2 actual_point;           // +0x10
    float approach_delta_dist;   // +0x18
    float last_shot_time;        // +0x1c
};
struct RecoilContext { float recoil_mult; }; // +0x00
// The donor's AimPunch is a third, unrelated layout.
// 'war' is a managed object, whereas WeaponContext is an embedded value type.
struct WeaponContextRecoilLayout {
    std::array<std::uint8_t, 0x48> before_recoil_context{};
    RecoilContext recoil_context;
    std::array<std::uint8_t, 0x24> between_context_and_state{};
    RecoilState recoil_state;
};
constexpr std::uintptr_t kWeaponContextRecoilContext = astra::offsets::field::uyg::kRecoilContext - astra::offsets::field::uyg::kWeaponContext;
constexpr std::uintptr_t kWeaponContextRecoilState = astra::offsets::field::uyg::kRecoilState - astra::offsets::field::uyg::kWeaponContext;
static_assert(offsetof(WeaponContextRecoilLayout, recoil_context) == 0x48, "WeaponContext recoil mismatch");
static_assert(offsetof(WeaponContextRecoilLayout, recoil_state) == 0x70, "WeaponContext state mismatch");
constexpr std::uintptr_t kWeaponStateRecoilState = 0x28;   // class war, TypeDefIndex 14839
constexpr std::uintptr_t kWeaponStateRecoilContext = 0x48; // class war, TypeDefIndex 14839
static_assert(astra::offsets::field::uyg::kRecoilContext == 0x78, "WeaponPart RecoilContext");
static_assert(astra::offsets::field::uyg::kRecoilState == 0xa0, "WeaponPart RecoilState");
static_assert(sizeof(RecoilState) == 0x20, "RecoilState size mismatch");
static_assert(offsetof(RecoilState, actual_point) == 0x10, "RecoilState point mismatch");
static_assert(offsetof(RecoilState, last_shot_time) == 0x1c, "RecoilState time mismatch");
static_assert(sizeof(RecoilContext) == sizeof(float), "RecoilContext size mismatch");
}
