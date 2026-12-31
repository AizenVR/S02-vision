#define IMGUI_DEFINE_MATH_OPERATORS
#include "stage.h"
#include "model.h"
#include "assets.h"
#include "drag_interaction.hpp"
#include "snap_layout.hpp"
#include "../weapon_icon.hpp"
#include "../cfg.hpp"
#include "../../func/esp_line_geometry.hpp"
#include "../theme/theme.hpp"
#include "../../func/esp_box_tint.hpp"
#include <Android_draw/draw.h>

#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace preview {
namespace {

using namespace ui;

SkinnedModel g_model;
bool  g_loaded = false;
bool  g_tried  = false;   // init() is attempted once, not every frame
const char* g_status = "not loaded";

float g_yaw   = 0.30f;
float g_pitch = 0.10f;
interaction::Controller g_touch;

// model.h takes a plain function pointer, so this cannot capture.
Blob find_texture(const char* name) {
    const std::vector<unsigned char>& blob = assets::file(name);
    if (blob.empty()) return Blob{};
    return Blob{ blob.data(), blob.size() };
}

ImU32 col_a(const ImVec4& c, float a) {
    ImVec4 v = c;
    v.w *= a;
    return ImGui::ColorConvertFloat4ToU32(v);
}

void draw_corner_box(ImDrawList* dl, const ImRect& r, ImU32 c, float thickness) {
    const float cx = ImMax(6.0f, r.GetWidth()  * cfg::esp_style::corner_ratio);
    const float cy = ImMax(6.0f, r.GetHeight() * cfg::esp_style::corner_ratio);
    // top-left
    dl->AddLine(r.Min, ImVec2(r.Min.x + cx, r.Min.y), c, thickness);
    dl->AddLine(r.Min, ImVec2(r.Min.x, r.Min.y + cy), c, thickness);
    // top-right
    dl->AddLine(ImVec2(r.Max.x, r.Min.y), ImVec2(r.Max.x - cx, r.Min.y), c, thickness);
    dl->AddLine(ImVec2(r.Max.x, r.Min.y), ImVec2(r.Max.x, r.Min.y + cy), c, thickness);
    // bottom-left
    dl->AddLine(ImVec2(r.Min.x, r.Max.y), ImVec2(r.Min.x + cx, r.Max.y), c, thickness);
    dl->AddLine(ImVec2(r.Min.x, r.Max.y), ImVec2(r.Min.x, r.Max.y - cy), c, thickness);
    // bottom-right
    dl->AddLine(r.Max, ImVec2(r.Max.x - cx, r.Max.y), c, thickness);
    dl->AddLine(r.Max, ImVec2(r.Max.x, r.Max.y - cy), c, thickness);
}

struct Handle { int element; ImRect rect; };
// Shared indices correspond to the named offsets in cfg::esp_style.
enum Item { Box, Health, Distance, Weapon, Bomber, HeadDot, Snapline, TargetLine, Skeleton };

cfg::esp_style::Offset& position(Item e) {
    using namespace cfg::esp_style;
    switch (e) {
    case Box: return box_pos;
    case Health: return health_pos; case Distance: return distance_pos;
    case Weapon: return weapon_pos; case Bomber: return bomber_pos;
    case HeadDot: return head_dot_pos; case Snapline: return snapline_pos;
    case TargetLine: return target_line_pos; case Skeleton: return box_pos; // unreachable: fixed element
    }
    return box_pos;
}
ImVec2 offset(Item e, const ImRect& box) {
    auto& v = position(e);
    return ImVec2(v.x * box.GetWidth(), v.y * box.GetHeight());
}
ImRect translated(const ImRect& r, ImVec2 delta) {
    return ImRect(r.Min + delta, r.Max + delta);
}
// The socket must align the rendered component, not the touch contact point.
// Long lines and the animated skeleton use stable actor-relative references;
// the other components use their own current rendered bounding rectangle.
struct DockGeometry {
    snap_layout::Point reference{};
    snap_layout::Point size{};
    bool valid=false;
};
DockGeometry component_dock(Item item, const std::vector<Handle>& handles,
                            const ImRect& body, const ImRect& scene) {
    DockGeometry result{};
    const auto d=offset(item,body);
    if (item==Box || item==Skeleton) {
        result.reference={body.GetCenter().x+d.x,body.GetCenter().y+d.y};
        result.size={body.GetWidth(),body.GetHeight()};
        result.valid=true;
        return result;
    }
    if (item==Snapline) {
        const auto line=esp_line_geometry::anchors(
            scene.GetWidth(),scene.GetHeight(),
            body.Min.x-scene.Min.x,body.Min.y-scene.Min.y,
            body.Max.x-scene.Min.x,body.Max.y-scene.Min.y,
            cfg::esp::line_origin);
        result.reference={scene.Min.x+line.end.x+d.x,
                          scene.Min.y+line.end.y+d.y};
        result.size={1.f,1.f};
        result.valid=true;
        return result;
    }
    if (item==TargetLine) {
        result.reference={body.GetCenter().x+d.x,body.Min.y+d.y};
        result.size={1.f,1.f};
        result.valid=true;
        return result;
    }
    for (const Handle& h:handles) {
        if (h.element != int(item)) continue;
        result.reference={h.rect.GetCenter().x,h.rect.GetCenter().y};
        result.size={h.rect.GetWidth(),h.rect.GetHeight()};
        result.valid=true;
        break;
    }
    return result;
}
std::vector<snap_layout::Point> occupied_sockets(Item moving,
                                                  const std::vector<Handle>& handles) {
    std::vector<snap_layout::Point> points;
    for (const auto& h:handles) {
        if (h.element==int(moving) || h.element==Box ||
            h.element==Skeleton || h.element==Snapline ||
            h.element==TargetLine || h.element==HeadDot) continue;
        points.push_back({h.rect.GetCenter().x,h.rect.GetCenter().y});
    }
    return points;
}
void draw_overlays(ImDrawList* dl, const ImRect& box, const ImRect& scene,
                   SkinnedModel& model, float a, std::vector<Handle>& handles) {
    a *= cfg::esp_style::opacity;
    const float S = style::S;
    const auto add = [&](Item i, ImRect r) {
        handles.push_back({int(i), r});
    };
    const ImVec4& preferred = cfg::esp::box_col;
    // Keep preview and live ESP sampling exactly the same selected color.
    constexpr float kPreviewDistanceMeters = 24.f;
    const auto resolved = esp_box_tint::resolve(
        {preferred.x, preferred.y, preferred.z, preferred.w},
        kPreviewDistanceMeters, cfg::esp::max_dist, cfg::esp_extra::gradient);
    const ImVec4 box_tint(resolved.r, resolved.g, resolved.b, resolved.a);
    if (cfg::esp::box) {
        const ImRect b = translated(box, offset(Box,box));
        const ImU32 c = col_a(box_tint,a);
        if(cfg::esp::box_type==2)
            dl->AddRectFilled(b.Min,b.Max,col_a(box_tint,a*.20f),cfg::esp::box_rounding);
        if (cfg::esp::box_type==1) draw_corner_box(dl,b,c,cfg::esp_style::box_thickness);
        else dl->AddRect(b.Min,b.Max,c,cfg::esp::box_rounding,0,cfg::esp_style::box_thickness);
        add(Box,b);
    }
    // Animated real model joints, rather than a fixed decorative stick figure.
    if (cfg::esp::skeleton) {
        static const char* links[][2] = {
            {"Head","Neck"},{"Neck","Spine2"},{"Spine2","Spine1"},
            {"Spine1","Spine"},{"Spine","Hips"},
            {"Spine2","LeftShoulder"},{"LeftShoulder","LeftArm"},
            {"LeftArm","LeftForeArm"},{"LeftForeArm","LeftHand"},
            {"Spine2","RightShoulder"},{"RightShoulder","RightArm"},
            {"RightArm","RightForeArm"},{"RightForeArm","RightHand"},
            {"Hips","LeftUpLeg"},{"LeftUpLeg","LeftLeg"},{"LeftLeg","LeftFoot"},
            {"Hips","RightUpLeg"},{"RightUpLeg","RightLeg"},{"RightLeg","RightFoot"}
        };
        const ImVec2 delta(0.f, 0.f); // joints stay attached to the animated 3D model
        const ImU32 ink=col_a(cfg::esp::skeleton_col,a);
        for (const auto& link:links) {
            const int i=model.find_joint(link[0]), j=model.find_joint(link[1]);
            if (i<0 || j<0) continue;
            const ImVec2 p=model.joint_screen(i)+delta;
            const ImVec2 q=model.joint_screen(j)+delta;
            if (!std::isfinite(p.x)||!std::isfinite(p.y)||
                !std::isfinite(q.x)||!std::isfinite(q.y)) continue;
            dl->AddLine(p,q,ink,1.6f*S);
        }
        // The skeleton is intentionally not a drag target. Touching its
        // joints falls through to 3D model rotation instead.
    }
    if (cfg::esp::health) {
        const ImVec2 d=offset(Health,box);
        const float w=cfg::esp_style::health_width, gap=cfg::esp_style::health_gap;
        const ImVec2 top(box.Min.x-gap-w+d.x,box.Min.y+d.y);
        const ImVec2 bot(box.Min.x-gap+d.x,box.Max.y+d.y);
        dl->AddRectFilled(top-ImVec2(1,1),bot+ImVec2(1,1),IM_COL32(0,0,0,int(170*a)),2.f);
        const float y=bot.y-(bot.y-top.y)*.72f;
        const ImVec4 hc=cfg::esp_style::health_gradient
            ? ImVec4(.40f,.82f,.42f,1.f):cfg::esp::health_col;
        dl->AddRectFilled(ImVec2(top.x,y),bot,col_a(hc,a),1.f);
        add(Health,ImRect(top-ImVec2(6,2),bot+ImVec2(6,2)));
    }
    if (cfg::esp::distance) {
        const char* text="24m";
        const float fs=fontDesc->FontSize*cfg::esp_style::distance_scale;
        const ImVec2 sz=fontDesc->CalcTextSizeA(fs,FLT_MAX,0.f,text);
        const ImVec2 d=offset(Distance,box);
        const ImVec2 p(box.Max.x+6.f+d.x,box.Min.y+(cfg::esp::bomber?32.f*S:0.f)+d.y);
        dl->AddText(fontDesc,fs,p,col_a(cfg::esp::distance_col,a),text);
        add(Distance,ImRect(p-ImVec2(4,3),p+sz+ImVec2(4,3)));
    }
    if (cfg::esp::headdot) {
        const ImVec2 d=offset(HeadDot,box);
        const ImVec2 c(box.GetCenter().x+d.x,box.Min.y+8.f*S+d.y);
        const float radius=4.2f*S*cfg::esp_style::head_dot_scale;
        dl->AddCircleFilled(c,radius,col_a(cfg::esp_style::head_dot_col,a),16);
        add(HeadDot,ImRect(c-ImVec2(12,12),c+ImVec2(12,12)));
    }
    if (cfg::esp::snapline) {
        const ImVec2 d=offset(Snapline,box);
        const auto line = esp_line_geometry::anchors(
            scene.GetWidth(), scene.GetHeight(),
            box.Min.x-scene.Min.x, box.Min.y-scene.Min.y,
            box.Max.x-scene.Min.x, box.Max.y-scene.Min.y,
            cfg::esp::line_origin);
        const ImVec2 start(scene.Min.x+line.start.x,scene.Min.y+line.start.y);
        const ImVec2 end(scene.Min.x+line.end.x+d.x,scene.Min.y+line.end.y+d.y);
        dl->AddLine(start,end,col_a(cfg::esp_style::snapline_col,a),cfg::esp_style::snapline_thickness);
        dl->AddCircleFilled(start,2.5f*S,col_a(cfg::esp_style::snapline_col,a));
        const ImVec2 lo(std::min(start.x,end.x),std::min(start.y,end.y));
        const ImVec2 hi(std::max(start.x,end.x),std::max(start.y,end.y));
        add(Snapline,ImRect(lo-ImVec2(10.f*S,10.f*S),hi+ImVec2(10.f*S,10.f*S)));
    }
    if (cfg::esp::target_line) {
        const ImVec2 d=offset(TargetLine,box);
        const ImVec2 p(box.Min.x-40.f*S+d.x,box.Min.y+box.GetHeight()*.8f+d.y);
        const ImVec2 q(box.GetCenter().x+d.x,box.Min.y+d.y);
        dl->AddLine(p,q,col_a(cfg::esp::target_line_col,a),cfg::esp_style::target_line_thickness);
        add(TargetLine,ImRect(ImVec2(std::min(p.x,q.x),std::min(p.y,q.y)),
                              ImVec2(std::max(p.x,q.x),std::max(p.y,q.y))));
    }
    if (cfg::esp::bomber) {
        const ImVec2 d=offset(Bomber,box);
        const ImVec2 p(box.Max.x+17.f*S+d.x,box.Min.y+3.f*S+d.y);
        weapon_icon_draw::draw(dl,"Bomb",p.x,p.y,21.f*S,26.f*S,IM_COL32(255,214,110,int(255*a)));
        add(Bomber,ImRect(p-ImVec2(15.f*S,1),p+ImVec2(16.f*S,27.f*S)));
    }
    if (cfg::esp::weapon) {
        const ImVec2 d=offset(Weapon,box);
        const float h=27.f*S*cfg::esp_style::icon_scale;
        const ImVec2 p(box.GetCenter().x+d.x,box.Max.y+3.f*S+d.y);
        weapon_icon_draw::draw(dl,"M4A1",p.x,p.y,64.f*S*cfg::esp_style::icon_scale,h,
                               col_a(cfg::esp::weapon_col,a));
        add(Weapon,ImRect(ImVec2(p.x-38*S,p.y-2),ImVec2(p.x+38*S,p.y+h+4)));
    }
}

} // namespace

void init() {
    if (g_loaded || g_tried) return;
    g_tried = true;
    const std::vector<unsigned char>& blob = assets::file("ct.nyxmdl");
    if (blob.empty()) {
        g_status = assets::dir().empty() ? "assets folder not found" : "ct.nyxmdl missing";
        return;
    }
    if (!g_model.load(Blob{ blob.data(), blob.size() }, &find_texture)) {
        g_status = "ct.nyxmdl rejected by the loader";
        return;
    }
    g_loaded = true;
    g_status = "ready";
}

void release_idle() {
    g_model.unload();
    assets::release_preview_resources();
    g_loaded = false;
    g_tried = false;
    g_status = "not loaded";
}

void shutdown() {
    g_model.unload();
    assets::shutdown();
    g_loaded = false;
    g_tried = false;
    g_status = "not loaded";
}

void reset() {
    g_yaw = 0.30f;
    g_pitch = 0.10f;
    if (g_loaded) g_model.restart();
}

bool ready() { return g_loaded; }
const char* status() { return g_status; }

void draw_card(ImVec2 pos, ImVec2 size, float alpha, bool edit_mode) {
    if (alpha < 0.01f || size.x <= 0.0f || size.y <= 0.0f) return;

    if (!g_loaded) init();

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float S = style::S;
    const ImRect card(pos, ImVec2(pos.x + size.x, pos.y + size.y));

    dl->AddRectFilled(card.Min, card.Max, col_a(clr::card, alpha), rad::window);
    dl->AddRect(card.Min, card.Max, col_a(clr::border_light, alpha), rad::window, 0, 1.5f);

    if (!g_loaded) {
        ImGui::PushFont(fontDesc);
        const ImVec2 text_size = ImGui::CalcTextSize(g_status);
        dl->AddText(ImVec2(card.GetCenter().x - text_size.x * 0.5f,
                           card.GetCenter().y - text_size.y * 0.5f),
                    col_a(clr::text_dim, alpha), g_status);
        ImGui::PopFont();
        return;
    }

    ImGuiIO& io = ImGui::GetIO();

    float dt = io.DeltaTime;
    if (dt <= 0.0f || dt > 0.1f) dt = 0.016f;
    g_model.advance(dt);

    const float inset = 26.0f;
    SkinnedModel::Camera cam;
    cam.viewport = ImRect(card.Min.x + inset, card.Min.y + inset,
                          card.Max.x - inset, card.Max.y - inset);
    cam.yaw = g_yaw;
    cam.pitch = g_pitch;

    // The box is fitted to the rest pose, so it stays put while the idle plays
    // and the model turns - same behavior as the reference menu.
    const ImRect rest = g_model.rest_bounds(cam, false);
    g_model.pose(cam);

    std::vector<Handle> handles;
    dl->PushClipRect(card.Min, card.Max, true);
    g_model.draw(dl, alpha);
    draw_overlays(dl, rest, card, g_model, alpha, handles);
    // Show only the conventional docking positions for the selected element.
    // Every socket accounts for the element's width and height, so a name
    // attaches above the head, while the vertical health bar hugs a side.
    if (edit_mode && g_touch.active() >= 0) {
        const Item item=Item(g_touch.active());
        const DockGeometry shape=component_dock(item,handles,rest,card);
        if (shape.valid) {
            const snap_layout::Rect area{{rest.Min.x,rest.Min.y},{rest.Max.x,rest.Max.y}};
            const snap_layout::Point finger{io.MousePos.x,io.MousePos.y};
            const auto sockets=snap_layout::traditional_sockets(int(item),area,shape.size);
            const auto hover=snap_layout::nearest_traditional(int(item),finger,
                area,shape.size,52.f*S,occupied_sockets(item,handles));
            for (size_t i=0;i<sockets.size();++i) {
                const auto pos=sockets[i].center;
                if (!card.Contains(ImVec2(pos.x,pos.y))) continue;
                const bool selected=hover.index==int(i);
                const float r=(selected?10.f:7.f)*S*.6f;
                dl->AddRectFilled(ImVec2(pos.x-r,pos.y-r),ImVec2(pos.x+r,pos.y+r),
                    IM_COL32(255,255,255,int((selected?250:205)*alpha)),4.5f*S*.5f);
                dl->AddRect(ImVec2(pos.x-r,pos.y-r),ImVec2(pos.x+r,pos.y+r),
                    IM_COL32(35,35,35,int((selected?245:155)*alpha)),
                    4.5f*S*.5f,0,selected?2.f:1.f);
            }
            if (hover.index>=0) {
                const char* label=sockets[size_t(hover.index)].label;
                const ImVec2 sz=ImGui::CalcTextSize(label);
                const ImVec2 pos(std::clamp(finger.x+10.f,card.Min.x+3.f,
                    std::max(card.Min.x+3.f,card.Max.x-sz.x-12.f)),
                    std::clamp(finger.y-26.f,card.Min.y+3.f,
                    std::max(card.Min.y+3.f,card.Max.y-sz.y-8.f)));
                dl->AddRectFilled(pos-ImVec2(4.f,2.f),pos+sz+ImVec2(4.f,2.f),
                    IM_COL32(0,0,0,int(255*alpha)),6.f);
                dl->AddText(pos,IM_COL32(250,250,250,int(255*alpha)),label);
            }
        }
    }
    dl->PopClipRect();

    // Interactive preview: Android touch reports a stale pointer on the first
    // down-frame, and the UI window needs an actual item (created in menu.cpp).
    std::vector<interaction::Handle> hitboxes;
    hitboxes.reserve(handles.size());
    for (const Handle& h : handles)
        hitboxes.push_back({h.element,
            {{h.rect.Min.x, h.rect.Min.y}, {h.rect.Max.x, h.rect.Max.y}}});
    const interaction::Motion motion = g_touch.update(io.MouseDown[0],
        {io.MousePos.x,io.MousePos.y},
        {{card.Min.x,card.Min.y},{card.Max.x,card.Max.y}},
        hitboxes, edit_mode, std::max(16.f, 12.f*S));
    if (edit_mode && motion.element >= 0 && motion.element != int(Skeleton) &&
        rest.GetWidth()>1.f && rest.GetHeight()>1.f) {
        auto& v=position(Item(motion.element));
        if (motion.released) {
            const Item item=Item(motion.element);
            const DockGeometry shape=component_dock(item,handles,rest,card);
            if (shape.valid) {
                const snap_layout::Rect area{{rest.Min.x,rest.Min.y},{rest.Max.x,rest.Max.y}};
                const snap_layout::Point drop{motion.pointer.x,motion.pointer.y};
                const auto result=snap_layout::nearest_traditional(
                    int(item),drop,area,shape.size,52.f*style::S,
                    occupied_sockets(item,handles));
                if (result.index>=0) {
                    interaction::move(v.x,v.y,
                        result.center.x-shape.reference.x,
                        result.center.y-shape.reference.y,
                        rest.GetWidth(),rest.GetHeight());
                }
            }
        } else {
            interaction::move(v.x, v.y, motion.dx, motion.dy,
                              rest.GetWidth(), rest.GetHeight());
        }
    } else if (motion.rotate) {
        g_yaw += motion.dx * .01f;
        g_pitch = std::clamp(g_pitch + motion.dy * .003f, -.35f, .55f);
    }

}

} // namespace preview
