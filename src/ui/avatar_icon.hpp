#pragma once

// Avatar drawing component for ESP Name. Never fabricates a portrait.
// Draws only actual textures supplied by an independently verified
// player-profile feed. The network ID alone is not an account UID.
#include "imgui.h"
#include "preview/assets.h"
#include <algorithm>
#include <cstdio>
#include <cstdint>

namespace avatar_icon {
struct Photo {
    ImTextureID texture = nullptr;
    int width = 0;
    int height = 0;
    explicit operator bool() const { return texture != nullptr && width > 0 && height > 0; }
};

inline bool draw(ImDrawList* dl, const Photo& photo,
                 const ImVec2& top_left, float size, float alpha = 1.f) {
    if (!dl || !photo || size <= 0.f || alpha <= 0.f) return false;
    const float radius = size * .5f;
    const int opacity = std::clamp(int(255.f * alpha), 0, 255);
    ImVec2 uv0(0.f, 0.f), uv1(1.f, 1.f);
    if (photo.width > photo.height) {
        const float delta = 0.5f * (1.f - float(photo.height) / float(photo.width));
        uv0.x = delta; uv1.x = 1.f - delta;
    } else if (photo.height > photo.width) {
        const float delta = 0.5f * (1.f - float(photo.width) / float(photo.height));
        uv0.y = delta; uv1.y = 1.f - delta;
    }
    dl->AddImageRounded(photo.texture, top_left,
                        ImVec2(top_left.x + size, top_left.y + size), uv0, uv1,
                        IM_COL32(255, 255, 255, opacity), radius);
    dl->AddCircle(ImVec2(top_left.x + radius, top_left.y + radius),
                  radius - .5f, IM_COL32(242, 242, 242, opacity), 24, 1.15f);
    return true;
}
} // namespace avatar_icon
