// Shared menu widgets and pointer interactions.

#define IMGUI_DEFINE_MATH_OPERATORS
#include "widgets.hpp"
#include "Android_draw/draw.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <functional>
#include <string>
#include <unordered_map>

namespace ui {

namespace style {
    static float dt = 0.016f;
    static bool clicked = false;

    static float lrp(float a, float b, float t) { return a + (b - a) * t; }
    static ImVec4 lrp_col(const ImVec4& a, const ImVec4& b, float t) {
        return ImVec4(lrp(a.x, b.x, t), lrp(a.y, b.y, t), lrp(a.z, b.z, t), lrp(a.w, b.w, t));
    }

    void tick() {
        clicked = false;
        static float lt = 0.f;
        float ct = ImGui::GetTime();
        if (lt > 0.f) dt = ImClamp(ct - lt, 0.001f, 0.1f);
        lt = ct;
    }

    float anim(const std::string& id, float tgt, float spd) {
        auto it = anims.find(id);
        if (it == anims.end()) { anims[id] = tgt; return tgt; }
        it->second = lrp(it->second, tgt, ImClamp(spd * dt, 0.f, 1.f));
        if (fabsf(it->second - tgt) < 0.001f) it->second = tgt;
        return it->second;
    }

    ImVec4 anim_col(const std::string& id, const ImVec4& tgt, float spd) {
        auto it = anim_colors.find(id);
        if (it == anim_colors.end()) { anim_colors[id] = tgt; return tgt; }
        it->second = lrp_col(it->second, tgt, ImClamp(spd * dt, 0.f, 1.f));
        return it->second;
    }

    ImU32 col(const ImVec4& c, float a) {
        return IM_COL32((int)(c.x * 255), (int)(c.y * 255), (int)(c.z * 255),
                        (int)(c.w * 255 * a * content_alpha));
    }

    bool popup() { return popup_open || !active_popup.empty(); }
    void close() { active_popup = ""; popup_open = false; }

    void popups() {
        if (active_popup.empty()) return;
        float pa = anim(active_popup + "_pa", 1.f, 18.f);
        if (pa < 0.01f) { active_popup = ""; return; }
        if (pa > 0.15f && ImGui::IsMouseClicked(0) && !clicked) {
            active_popup = "";
            popup_open = false;
        }
    }
}

namespace widgets {
    using namespace style;

    // --- metrics, in menu units (the menu itself is 1020 x 660) -------------
    namespace {
        constexpr float kRowH     = 60.f;
        constexpr float kSlideH   = 92.f;
        constexpr float kPadL     = 6.f;
        constexpr float kSwitchW  = 32.f;
        constexpr float kSwitchH  = 32.f;
        constexpr float kLabelX   = 12.f;  // classic left-aligned labels
        constexpr float kSwatchW  = 44.f;
        constexpr float kSwatchH  = 19.f;
        constexpr float kSwatchGap= 9.f;
        constexpr float kGroupTop = 18.f;
        constexpr float kGroupH   = 38.f;

        int   g_cols = 1;      // active column count
        int   g_col  = 0;      // next column to fill
        float g_row_y = 0.f;   // screen y of the row being filled
        bool  g_row_open = false;

        // Colour picker state, shared by every swatch.
        std::unordered_map<std::string, ImVec4> hsv_cache;
        // Keep tap state across frames: Android can deliver a stale position
        // on the initial touch-down frame; commit the selection on release.
        std::unordered_map<std::string, bool> mode_held;
        std::string picker;
        ImVec4* cp_ptr = nullptr;

        float avail_w() {
            return content_w > 0 ? content_w : ImGui::GetContentRegionAvail().x;
        }

        // Places the next row, honouring the active column count. Returns the
        // rect this widget owns; advances the ImGui cursor only when the row
        // is complete, so columns sit side by side.
        ImRect place(float height) {
            ImGuiWindow* w = ImGui::GetCurrentWindow();
            const float full = avail_w();
            const float cw = full / (float)g_cols;

            if (g_cols == 1) {
                ImVec2 p = w->DC.CursorPos;
                ImGui::Dummy(ImVec2(full, height));
                return ImRect(p, ImVec2(p.x + full, p.y + height));
            }

            if (!g_row_open) {
                g_row_y = w->DC.CursorPos.y;
                g_row_open = true;
                g_col = 0;
            }
            const float x = w->DC.CursorPos.x + cw * (float)g_col;
            ImRect r(ImVec2(x, g_row_y), ImVec2(x + cw - dp(10.f), g_row_y + height));

            g_col++;
            if (g_col >= g_cols) {
                g_col = 0;
                g_row_open = false;
                ImGui::Dummy(ImVec2(full, height));
            }
            return r;
        }

        ImRect switch_rect(const ImRect& row) {
            const float width = dp(kSwitchW);
            const float height = dp(kSwitchH);
            return ImRect(ImVec2(row.Max.x - width - dp(8.f), row.GetCenter().y - height * .5f),
                          ImVec2(row.Max.x - dp(8.f), row.GetCenter().y + height * .5f));
        }

        // Active controls use red without recoloring the rest of the menu.
        void draw_checkbox(ImDrawList* dl, const ImRect& r, bool on,
                           const std::string& id, float a, bool enabled) {
            const float t = anim(id + "_check", on ? 1.f : 0.f, 18.f);
            const float opacity = a * (enabled ? 1.f : .42f);
            const ImVec4 off(40.f/255.f, 40.f/255.f, 40.f/255.f, 1.f);
            const ImVec4 fill = ImLerp(off, clr::control_red, t);
            const float round = dp(9.f);
            dl->AddRectFilled(r.Min, r.Max, col(fill, opacity), round);
            dl->AddRect(r.Min, r.Max, col(clr::border_light, opacity * (1.f - t)), round);
            if (t <= .005f) return;
            const float w = r.GetWidth(), h = r.GetHeight();
            const ImVec2 a0(r.Min.x + w * .25f, r.Min.y + h * .52f);
            const ImVec2 b0(r.Min.x + w * .44f, r.Min.y + h * .71f);
            const ImVec2 c0(r.Min.x + w * .77f, r.Min.y + h * .33f);
            const ImU32 ink = col(ImVec4(.08f,.08f,.08f,1.f), opacity * t);
            dl->AddLine(a0, b0, ink, dp(3.4f));
            dl->AddLine(b0, c0, ink, dp(3.4f));
        }

        // One colour pill. Returns the rect it occupied. `v` null draws the
        // neutral grey pill the reference uses on rows that carry no colour.
        ImRect draw_swatch(ImDrawList* dl, ImVec2 right_center, int slot,
                           ImVec4* v, float a, bool enabled) {
            const float x1 = right_center.x - (float)slot * (dp(kSwatchW) + dp(kSwatchGap));
            const float x0 = x1 - dp(kSwatchW);
            const float y0 = right_center.y - dp(kSwatchH) * 0.5f;
            const float y1 = y0 + dp(kSwatchH);
            ImRect r(ImVec2(x0, y0), ImVec2(x1, y1));

            const float fade = enabled ? 1.f : 0.45f;
            if (v) {
                ImVec4 c = *v; c.w = 1.f;
                dl->AddRectFilled(r.Min, r.Max, col(c, a * fade), rad::pill + 2.f);
            } else {
                dl->AddRectFilled(r.Min, r.Max, col(clr::swatch_off, a * fade), rad::pill + 2.f);
            }
            dl->AddRect(r.Min, r.Max, col(clr::border, a * fade), rad::pill + 2.f);
            return r;
        }

        // Opens/closes the picker bound to `v`. Returns true if it consumed
        // the click.
        bool swatch_input(const ImRect& r, const std::string& ids, ImVec4* v) {
            if (!v) return false;
            if (!ImGui::IsMouseHoveringRect(r.Min, r.Max)) return false;
            if (!ImGui::IsMouseClicked(0) || clicked) return false;
            if (!active_popup.empty() && active_popup != ids) return false;

            if (active_popup == ids) {
                active_popup = ""; popup_open = false;
            } else {
                active_popup = ids;
                popup_open = true;
                cp_ptr = v;
                float hh, ss, vv;
                ImGui::ColorConvertRGBtoHSV(v->x, v->y, v->z, hh, ss, vv);
                hsv_cache[ids] = ImVec4(hh, ss, vv, 1.f);
            }
            clicked = true;
            return true;
        }

        // The picker panel itself, anchored under `anchor`.
        void draw_picker(const ImRect& anchor, const std::string& ids, ImVec4* v, float a) {
            if (active_popup != ids || cp_ptr != v) return;
            const float oa = anim(ids + "_o", 1.f, 18.f) * a;
            if (oa < 0.01f) return;

            if (hsv_cache.find(ids) == hsv_cache.end()) {
                float hh, ss, vv;
                ImGui::ColorConvertRGBtoHSV(v->x, v->y, v->z, hh, ss, vv);
                hsv_cache[ids] = ImVec4(hh, ss, vv, 1.f);
            }
            ImVec4& hsv = hsv_cache[ids];

            ImDrawList* fg = ImGui::GetForegroundDrawList();
            const float sv_sz = dp(150.f), hue_w = dp(26.f), p = dp(12.f), gap = dp(10.f);
            const float pw = p + sv_sz + gap + hue_w + p;
            const float ph = p + sv_sz + p;

            const ImVec2 viewport = ImGui::GetIO().DisplaySize;
            const float edge = dp(8.f);
            ImVec2 pmin(anchor.Max.x - pw, anchor.Max.y + dp(6.f));
            if (pmin.y + ph > viewport.y - edge)
                pmin.y = anchor.Min.y - ph - dp(6.f);
            pmin.x = ImClamp(pmin.x, edge, ImMax(edge, viewport.x - pw - edge));
            pmin.y = ImClamp(pmin.y, edge, ImMax(edge, viewport.y - ph - edge));
            ImVec2 pmax(pmin.x + pw, pmin.y + ph);

            fg->AddRectFilled(pmin, pmax, col(clr::bg_two, oa), 10.f);
            fg->AddRect(pmin, pmax, col(clr::border_light, oa), 10.f);

            ImVec2 sv_min(pmin.x + p, pmin.y + p);
            ImVec2 sv_max(sv_min.x + sv_sz, sv_min.y + sv_sz);
            ImVec2 hue_min(sv_max.x + gap, sv_min.y);
            ImVec2 hue_max(hue_min.x + hue_w, sv_max.y);

            ImVec4 hc;
            ImGui::ColorConvertHSVtoRGB(hsv.x, 1.f, 1.f, hc.x, hc.y, hc.z);
            const ImU32 hu = IM_COL32((int)(hc.x * 255), (int)(hc.y * 255), (int)(hc.z * 255), (int)(255 * oa));
            const ImU32 wht = IM_COL32(255, 255, 255, (int)(255 * oa));
            const ImU32 blk0 = IM_COL32(0, 0, 0, 0);
            const ImU32 blk = IM_COL32(0, 0, 0, (int)(255 * oa));

            fg->AddRectFilledMultiColor(sv_min, sv_max, wht, hu, hu, wht);
            fg->AddRectFilledMultiColor(sv_min, sv_max, blk0, blk0, blk, blk);
            fg->AddRect(sv_min, sv_max, col(clr::border_light, oa), 4.f);

            const float seg = (hue_max.y - hue_min.y) / 6.f;
            for (int i = 0; i < 6; i++) {
                ImVec4 c1, c2;
                ImGui::ColorConvertHSVtoRGB(i / 6.f, 1.f, 1.f, c1.x, c1.y, c1.z);
                ImGui::ColorConvertHSVtoRGB((i + 1) / 6.f, 1.f, 1.f, c2.x, c2.y, c2.z);
                const ImU32 u1 = IM_COL32((int)(c1.x*255), (int)(c1.y*255), (int)(c1.z*255), (int)(255*oa));
                const ImU32 u2 = IM_COL32((int)(c2.x*255), (int)(c2.y*255), (int)(c2.z*255), (int)(255*oa));
                fg->AddRectFilledMultiColor(ImVec2(hue_min.x, hue_min.y + seg * i),
                                            ImVec2(hue_max.x, hue_min.y + seg * (i + 1)), u1, u1, u2, u2);
            }
            fg->AddRect(hue_min, hue_max, col(clr::border_light, oa), 4.f);

            ImGuiIO& io = ImGui::GetIO();
            const ImVec2 mp = io.MousePos;
            if (io.MouseDown[0]) {
                if (picker.empty()) {
                    if (mp.x >= sv_min.x && mp.x <= sv_max.x && mp.y >= sv_min.y && mp.y <= sv_max.y) picker = ids + "_sv";
                    else if (mp.x >= hue_min.x && mp.x <= hue_max.x && mp.y >= hue_min.y && mp.y <= hue_max.y) picker = ids + "_hue";
                }
                if (picker == ids + "_sv") {
                    hsv.y = ImClamp((mp.x - sv_min.x) / (sv_max.x - sv_min.x), 0.f, 1.f);
                    hsv.z = 1.f - ImClamp((mp.y - sv_min.y) / (sv_max.y - sv_min.y), 0.f, 1.f);
                    ImGui::ColorConvertHSVtoRGB(hsv.x, hsv.y, hsv.z, v->x, v->y, v->z);
                    clicked = true;
                } else if (picker == ids + "_hue") {
                    hsv.x = ImClamp((mp.y - hue_min.y) / (hue_max.y - hue_min.y), 0.f, 1.f);
                    ImGui::ColorConvertHSVtoRGB(hsv.x, hsv.y, hsv.z, v->x, v->y, v->z);
                    clicked = true;
                }
            } else {
                picker = "";
            }

            const float cx = sv_min.x + hsv.y * (sv_max.x - sv_min.x);
            const float cy = sv_min.y + (1.f - hsv.z) * (sv_max.y - sv_min.y);
            fg->AddCircle(ImVec2(cx, cy), 7.f, IM_COL32(0, 0, 0, (int)(200 * oa)), 0, 3.f);
            fg->AddCircle(ImVec2(cx, cy), 7.f, wht, 0, 1.6f);

            const float hy = hue_min.y + hsv.x * (hue_max.y - hue_min.y);
            fg->AddRect(ImVec2(hue_min.x - 2.f, hy - 3.f), ImVec2(hue_max.x + 2.f, hy + 3.f), wht, 2.f, 0, 2.f);
        }
    } // namespace

    void columns(int n) {
        if (g_row_open) {               // close a half-filled row first
            ImGui::Dummy(ImVec2(avail_w(), dp(kRowH)));
            g_row_open = false;
        }
        g_cols = n < 1 ? 1 : n;
        g_col = 0;
    }

    void group(const char* name, float a, bool bright) {
        if (a < 0.01f) return;
        columns(1);
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        ImDrawList* dl = w->DrawList;
        ImVec2 p = w->DC.CursorPos;

        ImGui::PushFont(bright ? fontMedium : fontDesc);
        dl->AddText(ImVec2(p.x + dp(kPadL), p.y + dp(kGroupTop)),
                    col(bright ? clr::text_bright : clr::text_dim, a), name);
        ImGui::PopFont();

        ImGui::Dummy(ImVec2(avail_w(), dp(kGroupTop) + dp(kGroupH)));
    }

    bool checkbox(const char* name, bool* v, float a, ImVec4* c1, ImVec4* c2,
                  bool enabled, int* display_mode, const char* const* mode_labels) {
        if (a < 0.01f) return false;
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        if (w->SkipItems) return false;

        const ImRect r = place(dp(kRowH));
        if (r.Max.y < w->ClipRect.Min.y || r.Min.y > w->ClipRect.Max.y) return false;

        ImDrawList* dl = w->DrawList;
        const std::string base = std::string("cb_") + name;

        // Draw row feedback behind its controls so the mode label remains crisp.
        const bool hov = enabled && ImGui::IsMouseHoveringRect(r.Min, r.Max);
        const float ha = anim(base + "_h", hov && !popup() ? 1.f : 0.f, 14.f);
        if (ha > 0.01f)
            dl->AddRectFilled(r.Min, r.Max, col(clr::panel, a * ha * 0.7f), 8.f);

        // Fixney's checkbox stays at the far right. Optional VISION colour
        // pickers and the ESP mode selector remain independently clickable.
        const ImRect sw = switch_rect(r);
        const ImVec2 right(sw.Min.x - dp(10.f), r.GetCenter().y);
        ImRect sr1, sr2;
        bool on_swatch = false;
        if (c1 && c2) {
            sr2 = draw_swatch(dl, right, 0, c2, a, enabled);
            sr1 = draw_swatch(dl, right, 1, c1, a, enabled);
        } else if (c1) {
            sr1 = draw_swatch(dl, right, 0, c1, a, enabled);
        } else if (c2) {
            sr2 = draw_swatch(dl, right, 0, c2, a, enabled);
        }

        // Wide, rounded text selector immediately before the colour swatch.
        // Both Box and Linhas use the same touch control and three modes.
        bool mode_hovered = false;
        bool mode_changed = false;
        float selector_left = c1 ? sr1.Min.x : (c2 ? sr2.Min.x : sw.Min.x);
        if (display_mode && enabled) {
            static constexpr const char* kBoxLabels[3] = {"Box", "Corner", "Filled"};
            const char* const* labels = mode_labels ? mode_labels : kBoxLabels;
            *display_mode = std::clamp(*display_mode, 0, 2);
            const float h = dp(32.f);
            const float end_x = (c1 ? sr1.Min.x : (c2 ? sr2.Min.x : right.x)) - dp(9.f);
            ImGui::PushFont(fontMedium);
            const float label_end = r.Min.x + dp(kLabelX) + ImGui::CalcTextSize(name).x;
            const float max_w = end_x - label_end - dp(16.f);
            const float width = std::min(dp(156.f), std::max(0.f, max_w));
            if (width >= dp(78.f)) {
                const ImRect mode(ImVec2(end_x - width, right.y - h * .5f),
                                  ImVec2(end_x, right.y + h * .5f));
                selector_left = mode.Min.x;
                mode_hovered = ImGui::IsMouseHoveringRect(mode.Min, mode.Max);
                const bool touching = ImGui::IsMouseDown(0);
                const bool released = ImGui::IsMouseReleased(0);
                bool& held = mode_held[base];
                if (touching && mode_hovered && !popup()) held = true;
                if (released) {
                    if (held && !popup() && !clicked) {
                        *display_mode = (*display_mode + 1) % 3;
                        clicked = true;
                        mode_changed = true;
                    }
                    held = false;
                } else if (!touching) {
                    held = false;
                }
                const float radius = dp(11.f);
                const ImVec4 bg_color = ImVec4(0.f, 0.f, 0.f, 0.65f);
                dl->AddRectFilled(mode.Min, mode.Max, col(bg_color, a), radius);
                dl->AddRect(mode.Min, mode.Max,
                            col(mode_hovered ? clr::border_light : clr::border, a), radius);
                const char* selected = labels[*display_mode];
                const ImVec2 ts = ImGui::CalcTextSize(selected);
                dl->AddText(ImVec2(mode.GetCenter().x - ts.x * .5f,
                                   mode.GetCenter().y - ts.y * .5f),
                            col(clr::text_bright, a), selected);
            }
            ImGui::PopFont();
        }
        if (enabled) {
            if (c1 && swatch_input(sr1, base + "_1", c1)) on_swatch = true;
            if (c2 && swatch_input(sr2, base + "_2", c2)) on_swatch = true;
        }

        bool changed = false;
        if (hov && !on_swatch && !mode_hovered && !mode_changed &&
            ImGui::IsMouseClicked(0) && !popup() && !clicked) {
            *v = !*v;
            clicked = true;
            changed = true;
        }

        draw_checkbox(dl, sw, *v, base, a, enabled);

        ImGui::PushFont(fontMedium);
        const ImVec4 tc = *v ? clr::text : clr::text_dim;
        // Clip long labels before the independent selector/colour controls.
        dl->PushClipRect(ImVec2(r.Min.x, r.Min.y),
                         ImVec2(ImMax(r.Min.x, selector_left - dp(9.f)), r.Max.y), true);
        dl->AddText(ImVec2(r.Min.x + dp(kLabelX), r.GetCenter().y - fontMedium->FontSize * ui_scale * 0.5f),
                    col(tc, a * (enabled ? 1.f : 0.45f)), name);
        dl->PopClipRect();
        ImGui::PopFont();

        if (c1) draw_picker(sr1, base + "_1", c1, a);
        if (c2) draw_picker(sr2, base + "_2", c2, a);
        return changed;
    }

    bool slider(const char* name, float* v, float mn, float mx, float a, const char* fmt) {
        if (a < 0.01f || !v || !std::isfinite(*v) ||
            !std::isfinite(mn) || !std::isfinite(mx) || mx <= mn) return false;

        ImGuiWindow* w = ImGui::GetCurrentWindow();
        if (w->SkipItems) return false;
        columns(1);
        const ImRect row = place(dp(kSlideH));
        if (row.Max.y < w->ClipRect.Min.y || row.Min.y > w->ClipRect.Max.y) return false;

        const float inset = dp(14.f);
        const float x0 = row.Min.x + inset;
        const float x1 = row.Max.x - inset;
        const float cy = row.Min.y + dp(60.f);
        if (x1 <= x0) return false;

        const std::string id = std::string("sl_") + name;
        const ImRect touch(ImVec2(x0 - dp(7.f), cy - dp(22.f)),
                           ImVec2(x1 + dp(7.f), cy + dp(22.f)));
        static std::string dragging;
        const bool inside = ImGui::IsMouseHoveringRect(touch.Min, touch.Max);
        if (inside && ImGui::IsMouseDown(0) && !popup() && !clicked && dragging.empty())
            dragging = id;
        if (!ImGui::IsMouseDown(0) && dragging == id)
            dragging.clear();

        bool changed = false;
        if (dragging == id && !popup()) {
            const float t = ImClamp((ImGui::GetIO().MousePos.x - x0) / (x1 - x0), 0.f, 1.f);
            const float next = mn + t * (mx - mn);
            if (next != *v) { *v = next; changed = true; }
            clicked = true;
        }

        char value[48];
        std::snprintf(value, sizeof(value), fmt ? fmt : "%.1f", *v);
        ImDrawList* dl = w->DrawList;
        ImGui::PushFont(fontMedium);
        const ImVec2 val_size = ImGui::CalcTextSize(value);
        const float text_y = row.Min.y + dp(10.f);
        dl->PushClipRect(ImVec2(x0, row.Min.y),
                         ImVec2(ImMax(x0, x1 - val_size.x - dp(15.f)), cy - dp(17.f)), true);
        dl->AddText(ImVec2(x0, text_y), col(clr::text, a), name);
        dl->PopClipRect();
        dl->AddText(ImVec2(x1 - val_size.x, text_y), col(clr::text_bright, a), value);
        ImGui::PopFont();

        const float t = ImClamp((*v - mn) / (mx - mn), 0.f, 1.f);
        const float knob_x = ImLerp(x0, x1, t);
        const float track_h = dp(15.f);
        const float radius = track_h * 0.5f;
        dl->AddRectFilled(ImVec2(x0, cy - radius), ImVec2(x1, cy + radius),
                          col(clr::track, a), radius);
        if (t > 0.f)
            dl->AddRectFilled(ImVec2(x0, cy - radius),
                              ImVec2(ImMin(x1, ImMax(knob_x, x0 + radius)), cy + radius),
                              col(clr::control_red, a), radius);
        const float grow = anim(id + "_knob", dragging == id ? 1.f : 0.f, 16.f);
        const ImVec2 center(knob_x, cy);
        dl->AddCircleFilled(center, dp(12.f + grow * 1.2f), col(clr::handle, a), 32);
        return changed;
    }

    bool combo(const char* name, int* v, const std::vector<const char*>& items, float a) {
        if (a < 0.01f || items.empty()) return false;
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        if (w->SkipItems) return false;

        columns(1);
        const ImRect r = place(dp(kRowH));
        if (r.Max.y < w->ClipRect.Min.y || r.Min.y > w->ClipRect.Max.y) return false;

        ImDrawList* dl = w->DrawList;
        const int idx = ImClamp(*v, 0, (int)items.size() - 1);

        const bool hov = ImGui::IsMouseHoveringRect(r.Min, r.Max);
        const float ha = anim(std::string("cm_") + name + "_h", hov && !popup() ? 1.f : 0.f, 14.f);
        if (ha > 0.01f) dl->AddRectFilled(r.Min, r.Max, col(clr::panel, a * ha * 0.7f), 6.f);

        ImGui::PushFont(fontMedium);
        dl->AddText(ImVec2(r.Min.x + dp(kLabelX), r.GetCenter().y - fontMedium->FontSize * ui_scale * 0.5f), col(clr::text, a), name);
        const ImVec2 vs = ImGui::CalcTextSize(items[idx]);
        dl->AddText(ImVec2(r.Max.x - vs.x, r.GetCenter().y - fontMedium->FontSize * ui_scale * 0.5f), col(clr::value, a), items[idx]);
        ImGui::PopFont();

        // Tap cycles: the reference shows no dropdown panel anywhere.
        if (hov && ImGui::IsMouseClicked(0) && !popup() && !clicked) {
            *v = (idx + 1) % (int)items.size();
            clicked = true;
            return true;
        }
        return false;
    }

    void colorpick(const char* name, ImVec4* v, float a) {
        if (a < 0.01f) return;
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        if (w->SkipItems) return;

        const ImRect r = place(dp(kRowH));
        if (r.Max.y < w->ClipRect.Min.y || r.Min.y > w->ClipRect.Max.y) return;

        ImDrawList* dl = w->DrawList;
        const std::string ids = std::string("cp_") + name;

        const bool hov = ImGui::IsMouseHoveringRect(r.Min, r.Max);
        const float ha = anim(ids + "_h", hov && !popup() ? 1.f : 0.f, 14.f);
        if (ha > 0.01f) dl->AddRectFilled(r.Min, r.Max, col(clr::panel, a * ha * 0.7f), 6.f);

        ImGui::PushFont(fontMedium);
        dl->AddText(ImVec2(r.Min.x + dp(kLabelX), r.GetCenter().y - fontMedium->FontSize * ui_scale * 0.5f), col(clr::text, a), name);
        ImGui::PopFont();

        const ImRect sr = draw_swatch(dl, ImVec2(r.Max.x, r.GetCenter().y), 0, v, a, true);
        // The whole row opens the picker, not only the pill.
        ImRect wide(ImVec2(r.Min.x, r.Min.y), ImVec2(r.Max.x, r.Max.y));
        swatch_input(wide, ids, v);
        draw_picker(sr, ids, v, a);
    }

    void separator(float a) {
        if (a < 0.01f) return;
        columns(1);
        ImGui::Dummy(ImVec2(avail_w(), dp(6.f)));
    }

    bool button(const char* name, float a, std::function<void()> on_click) {
        if (a < 0.01f) return false;
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        if (w->SkipItems) return false;

        columns(1);
        const ImRect full = place(dp(62.f));
        if (full.Max.y < w->ClipRect.Min.y || full.Min.y > w->ClipRect.Max.y) return false;

        ImRect r(ImVec2(full.Min.x + dp(kPadL), full.Min.y + dp(4.f)), ImVec2(full.Max.x, full.Max.y - dp(4.f)));
        ImDrawList* dl = w->DrawList;

        const bool hov = ImGui::IsMouseHoveringRect(r.Min, r.Max);
        const float ha = anim(std::string("bt_") + name, hov && !popup() ? 1.f : 0.f, 16.f);

        dl->AddRectFilled(r.Min, r.Max, col(clr::panel, a * (0.8f + ha * 0.6f)), rad::tab);
        dl->AddRect(r.Min, r.Max, col(ha > 0.5f ? clr::border_light : clr::border, a), rad::tab);

        ImGui::PushFont(fontMedium);
        const ImVec2 ts = ImGui::CalcTextSize(name);
        dl->AddText(ImVec2(r.GetCenter().x - ts.x * 0.5f, r.GetCenter().y - ts.y * 0.5f),
                    col(ha > 0.5f ? clr::text_bright : clr::text, a), name);
        ImGui::PopFont();

        if (hov && ImGui::IsMouseClicked(0) && !popup() && !clicked) {
            clicked = true;
            if (on_click) on_click();
            return true;
        }
        return false;
    }
}

}
