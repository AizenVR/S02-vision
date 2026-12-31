#pragma once
namespace xuwyx::recovered {
struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
struct Mat4 { float value[16]; }; // Column-major, as read by native RVA 0x41cfe4.
}
