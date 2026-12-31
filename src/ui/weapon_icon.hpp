#pragma once
#include "../game/weapon_icons.hpp"
#include "preview/assets.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace weapon_icon_draw {
inline ImTextureID atlas_texture = (ImTextureID)0;
inline bool atlas_ready = false;

inline bool initialize_atlas() {
    atlas_texture = preview::assets::texture("weapon_atlas.png");
    atlas_ready = (atlas_texture != (ImTextureID)0);
    return atlas_ready;
}

inline void shutdown_atlas() {
    atlas_texture = (ImTextureID)0;
    atlas_ready = false;
}

inline bool draw(ImDrawList* dl, const char* weapon_name,
                 float cx, float y, float max_width, float max_height,
                 ImU32 tint) {
    if (!dl || max_width <= 0.f || max_height <= 0.f) return false;
    weapon_icons::IconUV uv{};
    if (!weapon_icons::lookup(weapon_name, uv)) return false;
    // No filesystem, PNG decode, or GPU allocation during an ESP frame.
    if (!atlas_ready || !atlas_texture) return false;
    const ImTextureID tex = atlas_texture;

    float h = std::min(max_height, max_width / std::max(uv.aspect, 0.05f));
    float w = h * uv.aspect;
    if (!std::isfinite(w) || !std::isfinite(h)) return false;
    const ImVec2 a(std::round(cx - w * .5f), std::round(y));
    const ImVec2 b(a.x + w, a.y + h);
    const ImVec2 uv0(uv.u0, uv.v0), uv1(uv.u1, uv.v1);
    const int alpha = (tint >> IM_COL32_A_SHIFT) & 255;
    dl->AddImage(tex, ImVec2(a.x+1.f, a.y+1.f), ImVec2(b.x+1.f, b.y+1.f),
                 uv0, uv1, IM_COL32(0,0,0,(alpha*150)/255));
    dl->AddImage(tex, a, b, uv0, uv1, tint);
    return true;
}

inline void unknown(ImDrawList* dl, float cx, float y, float height, ImU32 tint) {
    if (!dl) return;
    // An unknown ID is not silently mislabeled as a different weapon.
    const ImVec2 a(std::round(cx-height*.3f), std::round(y));
    const ImVec2 b(a.x+height*.6f, a.y+height);
    dl->AddRect(a,b,tint,2.f,0,1.f);
    const ImVec2 tx(a.x + height*.21f, a.y + height*.08f);
    dl->AddText(tx, tint, "?");
}
} // namespace weapon_icon_draw
