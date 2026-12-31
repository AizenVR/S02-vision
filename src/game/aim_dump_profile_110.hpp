#pragma once
#include <cstdint>

// Metadata de Standoff 2 1.1.0, validado contra os arquivos recebidos:
// dump.cs sha256: 5bf15ab30df4e8f91e9d9b457279fa5bc0d5bda3349eaac397198bc0a2ddc99e
// offsets.hpp sha256: 6035598ddcf174f6dde2f896baaf02e1e928830ff1444afcb77848532e424608
// TypeInfo = RVA do slot que contem o ponteiro de classe, NAO um ponteiro de objeto.
// Este perfil descreve layout estatico, NAO comprova um canal gravavel de camera.
namespace aim_dump110 {
inline constexpr std::uintptr_t kAimComponentTypeInfo = 0xCD36248; // yjp : lml<pme>
inline constexpr std::uintptr_t kAimComponentRotations = 0x38;    // yjp.zmyf : kgd*
inline constexpr std::uintptr_t kAimPivotFirst = 0x50;          // yjp.iohk : Transform*
inline constexpr std::uintptr_t kAimPivotSecond = 0x58;         // yjp.lotd : Transform*
inline constexpr std::uintptr_t kRotationClassTypeInfo = 0xCD31080; // kgd
inline constexpr std::uintptr_t kRotationView = 0x10;            // kgd.hzqi : Quaternion
inline constexpr std::uintptr_t kRotationYaw = 0x20;             // kgd.lacb : Quaternion
inline constexpr std::uintptr_t kAimSnapshotTypeInfo = 0xCD32E00; // pme : jrt<pme>
inline constexpr std::uintptr_t kAimSnapshotFirst = 0x10;       // pme.rpqp : float (sem eixo confirmado)
inline constexpr std::uintptr_t kAimSnapshotSecond = 0x14;      // pme.uqci : float (sem eixo confirmado)
inline constexpr std::uintptr_t kLookComponentTypeInfo = 0xCD2FBA8; // got, recebe Vector2
inline constexpr std::uintptr_t kLookComponentInputDependency = 0x30; // got.aqzu : wva*
inline constexpr std::uintptr_t kLookComponentPrimaryTransform = 0x48; // got.jsiz : Transform*
inline constexpr std::uintptr_t kLookComponentSecondaryTransform = 0x50; // got.msus : Transform*
inline constexpr std::uintptr_t kCameraControllerTypeInfo = 0xCD311F8; // kmc
inline constexpr std::uintptr_t kCameraControllerState = 0x10;  // cgy.elgy : bor*
inline constexpr std::uintptr_t kCameraControllerTransform = 0x18; // cgy.hlsr : Transform*
inline constexpr std::uintptr_t kCameraControllerCamera = 0x20; // cgy.kmek : Camera*
static_assert(kRotationYaw - kRotationView == 16, "kgd quaternion layout");
static_assert(kAimPivotSecond - kAimPivotFirst == 8, "yjp pivot pointer layout");
static_assert(kAimSnapshotSecond - kAimSnapshotFirst == 4, "pme float layout");
}
