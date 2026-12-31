
// ================================================================================
// Community links:
// - @imguisource_bot
// - @ImGui_Source_FIXNEY (ImGui Source)
// - @il2cpp_src (shit src 🧨)
// ================================================================================

// C++20 | Standoff 2 1.1.0 external | Android ARM64 / Unity 6000.3.13f1.
// The chams API submits local overlay geometry; it has no target execution API.
#pragma once
#include "../curtis/chams_geometry.hpp"
#include "imgui.h"
#include <vector>
namespace vision_curtis_chams {
struct Target { uint64_t object{},id{};Vector3 position{};bool visible{}; };
struct RenderSize { int width{},height{}; };
inline RenderSize render_size(int width,int height,float percent) {
    if(!std::isfinite(percent))percent=40.f;
    const float scale=std::clamp(percent,40.f,75.f)*.01f;
    return {std::max(2,int(width*scale+.5f)),std::max(2,int(height*scale+.5f))};
}
struct Diagnostics {
    const char* stage="Disabled";
    unsigned requested{},submitted{},drawn{},triangles{};
};
inline Diagnostics diagnostics;
inline constexpr const char* styles[]={"Flat","Shaded","Glow","Wireframe"};
inline bool use_visible_color(bool enabled,bool visible) { return enabled&&visible; }
void begin_frame();
void draw(const std::vector<Target>& targets,int width,int height,uint64_t scene);
void shutdown();
void pause();
}
