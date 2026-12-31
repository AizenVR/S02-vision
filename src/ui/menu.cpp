#define IMGUI_DEFINE_MATH_OPERATORS
#include "menu.hpp"
#include "bar.hpp"
#include "cfg.hpp"
#include "esp_style_prefs.hpp"
#include "aim_prefs.hpp"
#include "profile_store.hpp"
#include "native_streaming.hpp"
#include "profile_async.hpp"
#include "virtual_name_keyboard.hpp"
#include "menu_search.hpp"
#include "search_touch.hpp"
#include "profile_catalog.hpp"
#include "theme/theme.hpp"
#include "responsive.hpp"
#include "widgets/widgets.hpp"
#include "widgets/aim_bone_panel.hpp"
#include "preview/stage.h"
#include "preview/assets.h"
#include "../other/diag.hpp"
#include "../func/combat.hpp"
#include "../func/native_recoil.hpp"
#include "../protect/license.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "Android_draw/draw.h"
#include "version.hpp"
#include "../func/vibehack_aim_core.hpp"
#include "../func/aim_multi_bone.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <string>
#include <vector>
#include <cstring>

namespace ui::menu {
    using namespace style;
    using namespace widgets;

    static float ma = 0.f;
    static int tab = 0;            // Original VISION opens on Aim
    static int stab = 0;
    static bool drag = false;
    static ImVec2 doff = ImVec2(0, 0);
    static float scr_tgt = 0.f;
    static float scr_cur = 0.f;
    static float ta = 1.f;
    static bool tsw = false;
    static int ttab = 1;
    static int tstab = 0;

    static float mw = 1120.f;
    static float mh = 720.f;
    static float sw = 234.f;
    static float fh = 38.f;        // sidebar footer (version line)
    static float sth = 62.f;       // subtab strip
    static float logo_h = 192.f;   // sidebar logo block

    static float card_w = 330.f;   // preview card to the right of the menu
    static float card_gap = 18.f;

    static const char* kVersion = AL_RELEASE_VERSION;
    // kExpire is now dynamic — see sidebar_logo()

    static const char* tabs[] = { "Aim", "ESP", "Misc", "Skins", "Streaming", "Configs" };
    static constexpr int tc = sizeof(tabs) / sizeof(tabs[0]);
    static char search_query[64] = {};
    static bool search_shift = false;
    static bool search_bar_hovered = false;
    static search_touch::Activation search_activation;

    namespace sidebar_metrics {
        constexpr float search_height = 42.f;
        constexpr float search_tab_gap = 25.f;
        constexpr float tab_height = 45.f;
        constexpr float tab_gap = 7.f;
        constexpr float icon_size = 21.f;
        constexpr float icon_center_x = 24.f;
        constexpr float label_x = 60.f;
    }

    // Keep controls grouped by function without extra top-level tabs.
    static int subtab_count(int page) {
        switch (page) {
            case 0: return 3;
            case 1: return 2;
            case 2: return 4;
            case 3: return 0;
            default: return 0;
        }
    }
    static const char* subtab_name(int page, int index) {
        static const char* visual[] = {"PLAYERS", "OTHERS"};
        static const char* aim[] = {"AIMBOT", "SILENTAIM", "RECOIL"};
        static const char* misc[] = {"Camera", "HUD", "Tela", "RAGE"};
        if (index < 0 || index >= subtab_count(page)) return "";
        switch (page) {
            case 0: return aim[index];
            case 1: return visual[index];
            case 2: return misc[index];
            default: return "";
        }
    }

    static float lrp(float a, float b, float t) { return a + (b - a) * t; }

    static void shadow(ImVec2 p, ImVec2 s, float a) {
        if (a < 0.01f) return;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        bg->AddRectFilled(ImVec2(p.x - 3.f, p.y - 3.f), ImVec2(p.x + s.x + 3.f, p.y + s.y + 3.f), IM_COL32(0, 0, 0, (int)(50 * a)), 18.f);
        bg->AddRectFilled(ImVec2(p.x - 6.f, p.y - 6.f), ImVec2(p.x + s.x + 6.f, p.y + s.y + 6.f), IM_COL32(0, 0, 0, (int)(35 * a)), 21.f);
        bg->AddRectFilled(ImVec2(p.x - 10.f, p.y - 10.f), ImVec2(p.x + s.x + 10.f, p.y + s.y + 10.f), IM_COL32(0, 0, 0, (int)(20 * a)), 25.f);
        bg->AddRectFilled(ImVec2(p.x - 15.f, p.y - 15.f), ImVec2(p.x + s.x + 15.f, p.y + s.y + 15.f), IM_COL32(0, 0, 0, (int)(10 * a)), 29.f);
    }

    static void count_slider(const char* label, int* value, int min, int max, float a) {
        float f = static_cast<float>(*value);
        if (slider(label, &f, static_cast<float>(min), static_cast<float>(max), a, "%.0f"))
            *value = std::clamp(static_cast<int>(std::lround(f)), min, max);
    }

    // ---------------------------------------------------------------- aim ---
    // Segmented target priority uses the same rounded selection language as the tabs.
    static void target_priority_row(float a) {
        ImGui::TextColored(clr::text_dim, "Target Priority");
        ImGui::Dummy(ImVec2(0.f, dp(6.f)));
        constexpr const char* choices[] = { "FOV", "HP", "DISTANCE" };
        const float gap = dp(10.f);
        const float available = ImGui::GetContentRegionAvail().x;
        const float w = ImMax(dp(1.f), (available - 2.f * gap) / 3.f);
        const float h = dp(53.f);
        for (int i = 0; i < 3; ++i) {
            if (i) ImGui::SameLine(0.f, gap);
            ImGui::PushID(i);
            const bool pressed = ImGui::InvisibleButton("##target_priority", ImVec2(w, h));
            const bool hovered = ImGui::IsItemHovered();
            if (pressed) cfg::aim::target_mode = i;
            const bool selected = cfg::aim::target_mode == i;
            const ImVec2 p = ImGui::GetItemRectMin();
            const ImVec2 q = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float radius = dp(18.f);
            dl->AddRectFilled(p, q,
                col(selected ? clr::panel : (hovered ? clr::widget : clr::bg_two), a), radius);
            dl->AddRect(p, q,
                col(selected ? clr::accent_light : (hovered ? clr::border_light : clr::border), a),
                radius, 0, selected ? dp(2.f) : dp(1.f));
            const ImVec2 ts = ImGui::CalcTextSize(choices[i]);
            dl->AddText(ImVec2(p.x + (w - ts.x) * .5f, p.y + (h - ts.y) * .5f),
                        col(selected ? clr::text_bright : clr::text_dim, a), choices[i]);
            if (selected) {
                const ImVec2 centre(q.x - dp(13.f), p.y + dp(12.f));
                dl->AddCircleFilled(centre, dp(3.2f), col(clr::accent_light, a));
            }
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0.f, dp(12.f)));
    }

    static void aim_tab(float a) {
        switch (stab) {
            case 0: {
                aim_simple_controls::normalize();
                group("AIMBOT - Funcoes", a, true);
                checkbox("Enable", &cfg::aim::enabled, a);
                checkbox("Fire Check", &cfg::aim::fire_check, a);
                checkbox("Visible Check", &cfg::aim::visible_check, a);
                checkbox("Draw FOV", &cfg::aim::draw_fov, a);

                group("AIMBOT - Selecao", a, true);
                // Always visible, styled with VISION black/white/red controls.
                // Multiple body parts remain selectable; head is the default.
                if (aim_bone_panel(cfg::aim::bone_mask, a))
                    cfg::aim::bone = aim_multi_bone::first(cfg::aim::bone_mask);
                group("AIMBOT - Ajustes", a, true);
                slider("FOV", &cfg::aim::fov, 1.f, 85.f, a, "%.0f deg");
                slider("Suavidade", &cfg::aim::smooth_ms, 0.f,
                       aim_simple_controls::kMaxSmoothingMs, a, "%.0f ms");
                slider("Distancia maxima", &cfg::aim::max_dist, 1.f, 600.f, a, "%.0f m");
                break;
            }
            case 1:
                group("SILENTAIM - Disparos", a, true);
                checkbox("Enable Silent Aim", &cfg::silent::enabled, a);
                checkbox("Visible Check", &cfg::silent::visible_check, a);
                group("SILENTAIM - Selecao", a, true);
                if (aim_bone_panel(cfg::silent::bone_mask, a)) {}
                group("SILENTAIM - Ajustes", a, true);
                slider("FOV##Silent", &cfg::silent::fov, 1.f, 85.f, a, "%.0f deg");
                slider("Distancia##Silent", &cfg::silent::max_dist, 1.f, 600.f, a, "%.0f m");
                break;
            case 2:
                group("RECOIL", a, true);
                checkbox("No Recoil", &cfg::recoil::no_recoil, a);
                break;
        }
    }

    static void exploits_camera_subtab(float a) {
        group("Third Person", a, true);
        checkbox("Third Person", &cfg::exploits::third_person, a);
        slider("Distance", &cfg::exploits::third_person_distance, 1.f, 5.f, a, "%.2f");
        slider("Height", &cfg::exploits::third_person_height, -0.2f, 1.5f, a, "%.2f");
        slider("Shoulder", &cfg::exploits::third_person_shoulder, -1.f, 1.f, a, "%.2f");
    }

    // ------------------------------------------------------------ streaming ---
    enum class StreamActionIcon { Camera, Record, Stop };

    static void stream_action_icon(ImDrawList* dl, const ImVec2& c,
                                   StreamActionIcon icon, float a) {
        const ImU32 ink = col(clr::text_bright, a);
        if (icon == StreamActionIcon::Camera) {
            dl->AddRect(ImVec2(c.x - dp(15.f), c.y - dp(9.f)),
                        ImVec2(c.x + dp(15.f), c.y + dp(11.f)), ink, dp(5.f), 0, dp(2.f));
            dl->AddRectFilled(ImVec2(c.x - dp(9.f), c.y - dp(13.f)),
                              ImVec2(c.x + dp(1.f), c.y - dp(9.f)), ink, dp(2.f));
            dl->AddCircle(c, dp(6.5f), ink, 0, dp(2.f));
        } else {
            dl->AddCircle(c, dp(14.f), ink, 0, dp(2.f));
            if (icon == StreamActionIcon::Stop) {
                dl->AddRectFilled(ImVec2(c.x - dp(5.5f), c.y - dp(5.5f)),
                                  ImVec2(c.x + dp(5.5f), c.y + dp(5.5f)), ink, dp(2.f));
            } else {
                dl->AddCircleFilled(c, dp(7.f), ink);
            }
        }
    }

    static bool streaming_action_card(const char* id, const char* title,
                                      const char* action,
                                      StreamActionIcon glyph, bool enabled,
                                      float a) {
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = dp(96.f);
        ImGui::PushID(id);
        ImGui::BeginDisabled(!enabled);
        const bool pressed = ImGui::InvisibleButton("##streaming_action", ImVec2(width, height));
        const bool hovered = ImGui::IsItemHovered();
        const bool held = ImGui::IsItemActive();
        ImGui::EndDisabled();
        ImGui::PopID();

        const ImVec2 lo = ImGui::GetItemRectMin();
        const ImVec2 hi = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float opacity = enabled ? a : a * 0.45f;
        dl->AddRectFilled(lo, hi, col(held ? clr::widget : (hovered ? clr::panel : clr::bg_two), opacity), dp(17.f));
        dl->AddRect(lo, hi, col(hovered ? clr::accent_light : clr::border_light, opacity), dp(17.f), 0,
                    hovered ? dp(1.7f) : dp(1.f));

        const ImVec2 center(lo.x + dp(38.f), lo.y + height * .5f);
        dl->AddRectFilled(ImVec2(center.x - dp(23.f), center.y - dp(23.f)),
                          ImVec2(center.x + dp(23.f), center.y + dp(23.f)),
                          col(clr::panel, opacity), dp(13.f));
        stream_action_icon(dl, center, glyph, opacity);

        const bool compact = width < dp(420.f);
        const float text_x = lo.x + dp(76.f);
        const float action_space = compact ? dp(18.f) : dp(132.f);
        dl->PushClipRect(ImVec2(text_x, lo.y), ImVec2(hi.x - action_space, hi.y), true);
        ImGui::PushFont(fontMedium);
        dl->AddText(ImVec2(text_x, lo.y + (height - ImGui::GetFontSize()) * .5f),
                    col(clr::text_bright, opacity), title);
        ImGui::PopFont();
        dl->PopClipRect();

        if (!compact) {
            const ImVec2 b0(hi.x - dp(124.f), lo.y + dp(31.f));
            const ImVec2 b1(hi.x - dp(14.f), lo.y + dp(65.f));
            dl->AddRectFilled(b0, b1, col(clr::panel, opacity), dp(11.f));
            ImGui::PushFont(fontDesc);
            const ImVec2 txt = ImGui::CalcTextSize(action);
            dl->AddText(ImVec2((b0.x + b1.x - txt.x) * .5f, (b0.y + b1.y - txt.y) * .5f),
                        col(clr::text_bright, opacity), action);
            ImGui::PopFont();
        }
        return enabled && pressed;
    }

    static void streaming_tab(float a) {
        group("Captura de tela", a, true);
        if (streaming_action_card("capture", "Tirar print", "CAPTURAR", StreamActionIcon::Camera,
                                  !vision::streaming::screenshot_busy(), a)) {
            vision::streaming::request_screenshot(profile_store::directory());
        }

        ImGui::Dummy(ImVec2(0.f, dp(20.f)));
        group("Gravacao de tela", a, true);
        const bool active = vision::streaming::recording();
        if (streaming_action_card("record", active ? "Parar gravacao" : "Iniciar gravacao",
                                  active ? "FINALIZAR" : "GRAVAR",
                                  active ? StreamActionIcon::Stop : StreamActionIcon::Record,
                                  true, a)) {
            if (active) vision::streaming::stop_recording();
            else vision::streaming::start_recording(profile_store::directory());
        }
    }

    // ------------------------------------------------------------ visuals ---
    static void visuals_tab(float a) {
        switch (stab) {
            case 0:
                group("PLAYERS - ESP", a, true);
                checkbox("Box", &cfg::esp::box, a, &cfg::esp::box_col, nullptr, true, &cfg::esp::box_type);
                colorpick("Cor do ESP Box", &cfg::esp::box_col, a);
                checkbox("Health bar", &cfg::esp::health, a, &cfg::esp::health_col);
                if (cfg::esp::health) checkbox("Health loss trail", &cfg::esp_style::health_loss_trail, a);
                checkbox("Bomber", &cfg::esp::bomber, a, &cfg::esp::weapon_col);
                checkbox("Distance", &cfg::esp::distance, a, &cfg::esp::distance_col);
                checkbox("Weapon ESP", &cfg::esp::weapon, a, &cfg::esp::weapon_col);
                group("PLAYERS - Linhas", a, true);
                {
                    static constexpr const char* kLineOrigins[3] = {"Baixo", "Topo", "Centro"};
                    checkbox("Linhas", &cfg::esp::snapline, a, &cfg::esp_style::snapline_col,
                             nullptr, true, &cfg::esp::line_origin, kLineOrigins);
                }
                group("PLAYERS - Esqueleto e geometria", a, true);
                checkbox("Skeleton", &cfg::esp::skeleton, a, &cfg::esp::skeleton_col);
                checkbox("Juntas do esqueleto (S)", &cfg::esp::skeleton_joints, a, &cfg::esp::joint_col);
                if (cfg::esp::skeleton && cfg::esp::skeleton_joints)
                    slider("Tamanho das juntas", &cfg::esp::joint_radius, 1.f, 6.f, a, "%.1f");
                group("PLAYERS - Aparencia", a, true);
                checkbox("Gradiente de distancia (mantem a cor do Box)", &cfg::esp_extra::gradient, a);
                checkbox("Box glow", &cfg::esp_extra::glow, a);
                if (cfg::esp_extra::glow) {
                    slider("Glow radius", &cfg::esp_extra::glow_size, 2.f, 16.f, a, "%.0f px");
                    slider("Glow opacity", &cfg::esp_extra::glow_alpha, 0.05f, 0.85f, a, "%.2f");
                }
                slider("ESP opacity", &cfg::esp_style::opacity, 0.1f, 1.f, a, "%.2f");
                slider("Box thickness", &cfg::esp_style::box_thickness, 0.5f, 4.f, a, "%.1f");
                if (button("Restaurar cores padrao do ESP", a)) {
                    cfg::esp::box_col = ImVec4(1.f, 1.f, 1.f, 1.f);
                    cfg::esp::health_col = ImVec4(90/255.f,165/255.f,108/255.f,1.f);
                    cfg::esp::distance_col = ImVec4(114/255.f,114/255.f,114/255.f,1.f);
                    cfg::esp::weapon_col = ImVec4(122/255.f,150/255.f,180/255.f,1.f);
                    cfg::esp::skeleton_col = ImVec4(.85f,.85f,.85f,1.f);
                    cfg::esp_extra::grad_near = cfg::esp::box_col;
                    cfg::esp_extra::grad_far = cfg::esp::distance_col;
                    cfg::esp_extra::gradient = false;
                    cfg::esp_extra::glow = false;
                }

                break;
            case 1:
                group("OTHERS - Malhas 3D independentes", a, true);
                checkbox("Chams 3D", &cfg::chams::enabled, a, &cfg::chams::color);
                if (cfg::chams::enabled) {
                    static const std::vector<const char*> styles={"Flat","Shaded","Glow","Wireframe"};
                    combo("Chams style", &cfg::chams::style, styles, a);
                    slider("Chams opacity", &cfg::chams::opacity, 5.f, 100.f, a, "%.0f%%");
                    slider("Chams distance", &cfg::chams::range, 5.f, 600.f, a, "%.0fm");
                    slider("Curtis GPU scale", &cfg::chams::render_scale, 40.f, 75.f, a, "%.0f%%");
                    checkbox("Cor distinta para visiveis", &cfg::chams::visible_color_enabled, a,
                             &cfg::chams::visible_color);
                }
                group("OTHERS - Chapeu chines 3D", a, true);
                checkbox("Chapeu chines 3D", &cfg::esp::china_hat, a, &cfg::esp::hat_col);
                if (cfg::esp::china_hat)
                    slider("Raio do chapeu", &cfg::esp::hat_radius, .18f, .46f, a, "%.2f m");
                group("OTHERS - Indicadores adicionais", a, true);
                checkbox("Target line", &cfg::esp::target_line, a, &cfg::esp::target_line_col);
                checkbox("Head dot", &cfg::esp::headdot, a);
                checkbox("Destacar alvo proximo da mira", &cfg::esp::target_highlight, a);
                checkbox("Dano flutuante", &cfg::esp::floating_damage, a, &cfg::esp::damage_col);
                checkbox("Marcador de dano", &cfg::esp::damage_marker, a);

                checkbox("Box 3D (S)", &cfg::esp::box_3d, a, &cfg::esp::box_3d_col);
                if (cfg::esp::box_3d)
                    slider("Espessura 3D", &cfg::esp::box_3d_width, .5f, 4.f, a, "%.1f");
                checkbox("Setas fora da tela (S)", &cfg::esp::offscreen, a, &cfg::esp::arrow_col);
                if (cfg::esp::offscreen)
                    slider("Raio das setas", &cfg::esp::arrow_radius, 25.f, 48.f, a, "%.0f%%");

                group("OTHERS - Radar e mapa", a, true);
                checkbox("Exibir radar", &cfg::radar::enabled, a);
                if (cfg::radar::enabled) {
                    combo("Estilo", &cfg::radar::style, {"Circular", "Quadrado", "Direcional"}, a);
                    slider("Tamanho", &cfg::radar::size, 96.f, 250.f, a, "%.0f px");
                    slider("Alcance", &cfg::radar::range, 15.f, 250.f, a, "%.0f m");
                }
                checkbox("Bomb Timer", &cfg::world::bomb_timer, a);
                break;
        }
    }

    // The unfinished Skins page uses the same centered placeholder as RAGE.
    // No selection controls or skin runtime actions are reachable from this UI.
    static void coming_soon(float a) {
        const char* message = "EM BREVE";
        const ImVec2 area = ImGui::GetContentRegionAvail();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::PushFont(fontBold);
        const ImVec2 size = ImGui::CalcTextSize(message);
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(origin.x + std::max(0.f, (area.x - size.x) * .5f),
                   origin.y + std::max(dp(30.f), (area.y - size.y) * .5f)),
            col(clr::text_bright, a), message);
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(std::max(1.f, area.x), std::max(dp(140.f), area.y)));
    }

    static void misc_tab(float a) {
        switch (stab) {
            case 0:
                exploits_camera_subtab(a);
                group("Fonte da camera do ESP", a, true);
                combo("Rotation source", &cfg::camera::rotation_source,
                      {"View state", "Pivot transform", "Weapon transform"}, a);
                combo("Camera pivot", &cfg::camera::pivot,
                      {"Primary", "Secondary"}, a);
                slider("Camera FOV", &cfg::camera::fov, 35.f, 100.f, a, "%.0f deg");
                slider("Eye height", &cfg::camera::eye_height, 1.f, 2.2f, a, "%.2f m");
                break;
            case 1:
                group("HUD e mira visual", a, true);

                checkbox("Crosshair", &cfg::crosshair::enabled, a, &cfg::crosshair::color);
                if (cfg::crosshair::enabled) {
                    checkbox("Center dot", &cfg::crosshair::dot, a);
                    checkbox("Contorno da mira", &cfg::crosshair::outline, a);
                    slider("Line size", &cfg::crosshair::size, 2.f, 30.f, a, "%.0f px");
                    slider("Line gap", &cfg::crosshair::gap, 0.f, 16.f, a, "%.0f px");
                    slider("Line thickness", &cfg::crosshair::width, .5f, 4.f, a, "%.1f px");
                }
                checkbox("FPS HUD", &cfg::hud::fps, a);
                checkbox("3D preview", &cfg::menu::show_preview, a);

                break;
            case 2:
                group("Filtros visuais de tela", a, true);

                checkbox("Tonalizacao da tela", &cfg::cinematic::night, a, &cfg::cinematic::tint);
                if (cfg::cinematic::night)
                    slider("Intensidade da tonalizacao", &cfg::cinematic::darkness, 0.f, 75.f, a, "%.0f%%");

                checkbox("Vinheta (bordas escuras)", &cfg::cinematic::vignette, a);
                if (cfg::cinematic::vignette)
                    slider("Forca da vinheta", &cfg::cinematic::edge_strength, 0.f, 85.f, a, "%.0f%%");

                group("Clima da tela", a, true);
                checkbox("Chuva 2D", &cfg::ambient::rain, a);
                if (cfg::ambient::rain) {
                    slider("Transparencia da chuva", &cfg::ambient::rain_opacity, .05f, 1.f, a, "%.2f");
                    count_slider("Gotas", &cfg::ambient::rain_count, 8, 128, a);
                }
                checkbox("Neve 2D", &cfg::ambient::snow, a);
                if (cfg::ambient::snow) {
                    slider("Transparencia da neve", &cfg::ambient::snow_opacity, .05f, 1.f, a, "%.2f");
                    count_slider("Flocos", &cfg::ambient::snow_count, 8, 128, a);
                }

                break;
            case 3: coming_soon(a); break;
        }
    }

    // ------------------------------------------------------------- configs --
    // Profiles are encrypted using a locally generated device key (no password field).
    struct ProfileUi {
        bool initialized = false;
        bool delete_pending = false;
        int last_visible_frame = -10;
        double next_rescan = 0.0;
        char filename[64] = {};
        profile_catalog::Catalog catalog;
        std::string notice;

        void reload(const std::string& preferred = {}, bool copy_name = false) {
            catalog.refresh(profile_store::list());
            if (!preferred.empty()) catalog.choose(preferred);
            if (copy_name && catalog.has_selection()) {
                std::snprintf(filename, sizeof(filename), "%s", catalog.selected.c_str());
            }
            next_rescan = ImGui::GetTime() + 2.0;
        }
        std::string chosen() const { return catalog.selected; }
        void choose(const std::string& name) {
            if (catalog.choose(name)) {
                std::snprintf(filename, sizeof(filename), "%s", name.c_str());
                delete_pending = false;
                notice.clear();
            }
        }
    };

    static ProfileUi profile_ui;

    static void profile_cards(float a) {
        const auto& names = profile_ui.catalog.names;
        if (names.empty()) {
            ImGui::TextColored(clr::text_dim, "Nenhum perfil salvo.");
            return;
        }
        const float gap = dp(10.f);
        const float available = ImGui::GetContentRegionAvail().x;
        const int columns = available >= dp(500.f) ? 2 : 1;
        const float cell_width = (available - gap * (columns - 1)) / columns;
        const float cell_height = dp(58.f);

        for (size_t i = 0; i < names.size(); ++i) {
            if (columns == 2 && i % 2) ImGui::SameLine(0.f, gap);
            const std::string& name = names[i];
            const bool selected = (profile_ui.catalog.selected == name);
            ImGui::PushID(name.c_str());
            const bool pressed = ImGui::InvisibleButton("##saved_config", ImVec2(cell_width, cell_height));
            const bool hovered = ImGui::IsItemHovered();
            const ImVec2 top = ImGui::GetItemRectMin();
            const ImVec2 bottom = ImGui::GetItemRectMax();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float rounding = dp(20.f);
            draw->AddRectFilled(top, bottom,
                col(selected ? clr::panel : (hovered ? clr::widget : clr::bg_two), a), rounding);
            draw->AddRect(top, bottom,
                col(selected ? clr::accent_light : (hovered ? clr::border_light : clr::border), a),
                rounding, 0, selected ? dp(1.8f) : dp(1.f));
            const ImVec2 text_pos(top.x + dp(15.f), top.y + dp(18.f));
            const std::string label = name + ".json";
            draw->PushClipRect(ImVec2(text_pos.x, top.y),
                               ImVec2(bottom.x - dp(28.f), bottom.y), true);
            draw->AddText(text_pos, col(selected ? clr::text_bright : clr::text, a), label.c_str());
            draw->PopClipRect();
            if (selected) {
                const ImVec2 center(bottom.x - dp(13.f), (top.y + bottom.y) * 0.5f);
                draw->AddCircleFilled(center, dp(4.f), col(clr::accent_light, a));
            }
            if (pressed) profile_ui.choose(name);
            ImGui::PopID();
            if ((i + 1) % columns == 0 && i + 1 < names.size())
                ImGui::Dummy(ImVec2(0.f, gap));
        }
    }

    static bool profile_action(const char* label, float width, float height) {
        return ImGui::Button(label, ImVec2(width, height));
    }

    static std::string name_keyboard_previous;
    static bool name_keyboard_shift = true;
    static bool name_keyboard_symbols = false;

    static bool name_key(const char* caption, float width, float height, bool prominent = false) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, dp(15.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, dp(prominent ? 1.8f : 1.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(dp(5.f), dp(8.f)));
        ImGui::PushStyleColor(ImGuiCol_Button, prominent ? clr::panel : clr::widget);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, clr::panel);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, clr::accent_dark);
        ImGui::PushStyleColor(ImGuiCol_Border, prominent ? clr::accent_light : clr::border_light);
        ImGui::PushStyleColor(ImGuiCol_Text, clr::text_bright);
        const bool clicked = ImGui::Button(caption, ImVec2(width, height));
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(3);
        return clicked;
    }

    // Touch-friendly search, modelled on the Fixney top-bar magnifier.
    // Search results only navigate to existing settings: no config writes here.
    static void render_search_popup() {
        const ImGuiIO& io = ImGui::GetIO();
        const float w = ImMax(dp(280.f), ImMin(dp(640.f), io.DisplaySize.x - dp(24.f)));
        const float h = ImMax(dp(310.f), ImMin(dp(580.f), io.DisplaySize.y - dp(20.f)));
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * .5f, io.DisplaySize.y * .5f),
                                ImGuiCond_Appearing, ImVec2(.5f, .5f));
        ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Appearing);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, dp(22.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(dp(16.f), dp(16.f)));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(dp(6.f), dp(6.f)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, dp(13.f));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, clr::bg);
        ImGui::PushStyleColor(ImGuiCol_Border, clr::border_light);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, clr::widget);
        ImGui::PushStyleColor(ImGuiCol_Text, clr::text_bright);
        if (ImGui::BeginPopupModal("##vision_search", nullptr,
                                  ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextColored(clr::text_bright, "Pesquisar");

            ImGui::PushItemWidth(-1.f);
            ImGui::InputTextWithHint("##vision_search_text", "Buscar ESP, Aim, HUD...",
                                     search_query, sizeof(search_query));
            ImGui::PopItemWidth();

            const auto results = ui::menu_search::find(search_query, 40);
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            const float total = ImGui::GetContentRegionAvail().x;
            const float kh = ImMax(dp(30.f), ImMin(dp(40.f), io.DisplaySize.y * .075f));
            const float keyboard_space = kh * 6.f + gap * 7.f + dp(16.f);
            const float results_h = ImMax(dp(60.f), ImGui::GetContentRegionAvail().y - keyboard_space - dp(22.f));
            ImGui::BeginChild("##vision_search_results", ImVec2(0.f, results_h), true);
            if (!results.empty()) {
                for (const auto* result : results) {
                    ImGui::PushID(result);
                    const float row_h = dp(39.f);
                    const bool selected = ImGui::Selectable(result->label, false, 0, ImVec2(0.f, row_h));
                    const float right_edge = ImGui::GetItemRectMax().x - dp(9.f);
                    const char* page = ui::menu_search::pages[result->tab];
                    const char* subpage = ui::menu_search::subpages[result->tab][result->subtab];
                    const std::string location = *subpage ? std::string(page) + " / " + subpage : page;
                    const float tw = ImGui::CalcTextSize(location.c_str()).x;
                    if (tw < total * .48f)
                        ImGui::GetWindowDrawList()->AddText(
                            ImVec2(right_edge - tw, ImGui::GetItemRectMin().y + dp(11.f)),
                            col(clr::text_dim), location.c_str());
                    if (selected) {
                        tab = result->tab;
                        stab = result->subtab;
                        ttab = tab;
                        tstab = stab;
                        tsw = false;
                        ta = 1.f;
                        scr_tgt = scr_cur = 0.f;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::PopID();
                }
            } else if (search_query[0]) {
                ImGui::TextColored(clr::text_dim, "Nenhuma opcao encontrada.");
            }
            ImGui::EndChild();

            // Hardware keyboard is supported by InputTextWithHint; these
            // on-screen keys make search usable without an Android IME bridge.
            const auto key_row = [&](const char* keys) {
                const size_t n = std::strlen(keys);
                const float key_w = ImMax(dp(8.f), (total - gap * (n - 1)) / n);
                for (size_t i = 0; i < n; ++i) {
                    if (i) ImGui::SameLine(0.f, gap);
                    ImGui::PushID(static_cast<int>(i));
                    ImGui::PushID(keys);
                    char key[2] = {keys[i], 0};
                    if (search_shift && key[0] >= 'a' && key[0] <= 'z') key[0] -= 32;
                    if (name_key(key, key_w, kh))
                        ui::virtual_name_keyboard::append(search_query, sizeof(search_query), key[0]);
                    ImGui::PopID();
                    ImGui::PopID();
                }
            };
            key_row("1234567890");
            key_row("qwertyuiop");
            key_row("asdfghjkl");
            key_row("zxcvbnm");
            const float key_w = (total - 3.f * gap) * .25f;
            if (name_key("Maiusculas", key_w, kh, search_shift)) search_shift = !search_shift;
            ImGui::SameLine(0.f, gap);
            if (name_key("Espaco", key_w, kh))
                ui::virtual_name_keyboard::append(search_query, sizeof(search_query), ' ');
            ImGui::SameLine(0.f, gap);
            if (name_key("Apagar", key_w, kh)) ui::virtual_name_keyboard::backspace(search_query);
            ImGui::SameLine(0.f, gap);
            if (name_key("Limpar", key_w, kh)) search_query[0] = 0;
            const float half = (total - gap) * .5f;
            if (name_key("Fechar", half, kh)) ImGui::CloseCurrentPopup();
            ImGui::SameLine(0.f, gap);
            if (name_key("Voltar ao menu", half, kh, true)) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(4);
    }

    static void render_search_bar(ImDrawList* dl, ImVec2 start, float width, float a) {
        const float height = dp(sidebar_metrics::search_height);
        const ImVec2 end(start.x + width, start.y + height);
        ImGui::SetCursorScreenPos(start);
        const bool pressed = ImGui::InvisibleButton("##vision_search_open", ImVec2(width, height));
        search_bar_hovered = ImGui::IsMouseHoveringRect(start, end);
        const bool released = search_activation.update(ImGui::IsMouseDown(0),
                                                       ImGui::IsMouseReleased(0),
                                                       search_bar_hovered);
        if ((released || pressed) && a > 0.5f) {
            search_shift = false;
            search_activation.armed = false;
            drag = false;
            ImGui::OpenPopup("##vision_search");
        }

        const ImVec4 background = search_bar_hovered ? clr::panel : clr::widget;
        dl->AddRectFilled(start, end, col(background, a), dp(13.f));
        dl->AddRect(start, end,
                    col(search_bar_hovered ? clr::accent_light : clr::border_light, a),
                    dp(13.f), 0, dp(search_bar_hovered ? 1.3f : 1.f));
        const ImVec2 lens(start.x + dp(18.f), start.y + height * .47f);
        dl->AddCircle(lens, dp(6.2f), col(clr::text_dim, a), 20, dp(1.8f));
        dl->AddLine(ImVec2(lens.x + dp(4.5f), lens.y + dp(4.5f)),
                    ImVec2(lens.x + dp(10.f), lens.y + dp(10.f)), col(clr::text_dim, a), dp(1.8f));
        const char* hint = search_query[0] ? search_query : "Pesquisar...";
        const ImVec2 text_start(start.x + dp(37.f), start.y + (height - ImGui::GetTextLineHeight()) * .5f);
        dl->PushClipRect(ImVec2(text_start.x, start.y), ImVec2(end.x - dp(8.f), end.y), true);
        dl->AddText(text_start, col(search_query[0] ? clr::text_bright : clr::text_dim, a), hint);
        dl->PopClipRect();
    }

    static void render_config_keyboard() {
        const ImGuiIO& io = ImGui::GetIO();
        const float w = ImMax(dp(1.f), ImMin(dp(640.f), io.DisplaySize.x - dp(28.f)));
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * .5f, io.DisplaySize.y * .5f),
                                ImGuiCond_Appearing, ImVec2(.5f, .5f));
        ImGui::SetNextWindowSize(ImVec2(w, 0.f), ImGuiCond_Appearing);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, dp(28.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, dp(1.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, dp(16.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(dp(18.f), dp(18.f)));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(dp(7.f), dp(8.f)));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, clr::bg);
        ImGui::PushStyleColor(ImGuiCol_Border, clr::border_light);
        ImGui::PushStyleColor(ImGuiCol_Text, clr::text_bright);
        if (ImGui::BeginPopupModal("##config_virtual_keyboard", nullptr,
                                  ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize)) {
            ImGui::TextColored(clr::text_bright, "Teclado de configuracoes");

            ImGui::Dummy(ImVec2(0.f, dp(5.f)));
            // Preview and keys share the Configs surface and rounded selection palette.
            const float total = ImGui::GetContentRegionAvail().x;
            const float preview_h = dp(56.f);
            ImGui::InvisibleButton("##name_preview", ImVec2(total, preview_h));
            const ImVec2 p = ImGui::GetItemRectMin();
            const ImVec2 q = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p, q, col(clr::widget), dp(18.f));
            dl->AddRect(p, q, col(clr::border_light), dp(18.f), 0, dp(1.f));
            const char* preview = profile_ui.filename[0] ? profile_ui.filename : "Digite o nome...";
            dl->PushClipRect(ImVec2(p.x + dp(14.f), p.y),
                             ImVec2(q.x - dp(14.f), q.y), true);
            dl->AddText(ImVec2(p.x + dp(15.f), p.y + (preview_h - ImGui::GetTextLineHeight()) * .5f),
                        col(profile_ui.filename[0] ? clr::text_bright : clr::text_dim), preview);
            dl->PopClipRect();
            ImGui::Dummy(ImVec2(0.f, dp(5.f)));
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            const float h = ImMax(dp(30.f), ImMin(dp(46.f), io.DisplaySize.y / 11.f));
            const auto key_row = [&](const std::string& keys, bool caps) {
                const float k = ImMax(dp(10.f), (total - gap * (keys.size() - 1)) / keys.size());
                for (size_t i = 0; i < keys.size(); ++i) {
                    if (i) ImGui::SameLine(0.f, gap);
                    char c = keys[i];
                    if (caps && c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
                    char label[2] = { c, 0 };
                    ImGui::PushID(keys.c_str());
                    ImGui::PushID(static_cast<int>(i));
                    if (name_key(label, k, h))
                        ui::virtual_name_keyboard::append(profile_ui.filename,
                                                           sizeof(profile_ui.filename), c);
                    ImGui::PopID();
                    ImGui::PopID();
                }
            };
            if (name_keyboard_symbols) {
                key_row("1234567890", false);
                key_row("_-", false);
            } else {
                key_row("1234567890", false);
                key_row("qwertyuiop", name_keyboard_shift);
                key_row("asdfghjkl", name_keyboard_shift);
                key_row("zxcvbnm", name_keyboard_shift);
            }
            const float quarter = ImMax(dp(1.f), (total - 3.f * gap) / 4.f);
            if (name_key(name_keyboard_symbols ? "ABC" : "123/_", quarter, h))
                name_keyboard_symbols = !name_keyboard_symbols;
            ImGui::SameLine(0.f, gap);
            if (name_key("Shift", quarter, h, name_keyboard_shift))
                name_keyboard_shift = !name_keyboard_shift;
            ImGui::SameLine(0.f, gap);
            if (name_key("Apagar", quarter, h))
                ui::virtual_name_keyboard::backspace(profile_ui.filename);
            ImGui::SameLine(0.f, gap);
            if (name_key("Limpar", quarter, h)) profile_ui.filename[0] = 0;
            const float half_space = ImMax(dp(1.f), (total - 2.f * gap) * .5f);
            const float small = ImMax(dp(1.f), (total - 2.f * gap) * .25f);
            if (name_key("Espaco", half_space, h))
                ui::virtual_name_keyboard::append(profile_ui.filename,
                                                   sizeof(profile_ui.filename), ' ');
            ImGui::SameLine(0.f, gap);
            if (name_key("_", small, h))
                ui::virtual_name_keyboard::append(profile_ui.filename,
                                                   sizeof(profile_ui.filename), '_');
            ImGui::SameLine(0.f, gap);
            if (name_key("-", small, h))
                ui::virtual_name_keyboard::append(profile_ui.filename,
                                                   sizeof(profile_ui.filename), '-');
            ImGui::Dummy(ImVec2(0.f, dp(3.f)));
            const float half = ImMax(dp(1.f), (total - gap) * .5f);
            if (name_key("Cancelar", half, h)) {
                std::snprintf(profile_ui.filename, sizeof(profile_ui.filename), "%s",
                              name_keyboard_previous.c_str());
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine(0.f, gap);
            if (name_key("Confirmar", half, h, true)) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(5);
    }

    // Existing Configs page: selectable accent palette; no new top-level page.
    static void theme_palette(float a) {
        group("Cor do tema", a, true);
        struct Preset { const char* label; ImVec4 value; };
        const Preset presets[] = {
            {"Preto", ImVec4(0.f,0.f,0.f,1.f)},
            {"Rubi", ImVec4(.96f,.25f,.31f,1.f)},
            {"Azul", ImVec4(.30f,.59f,1.f,1.f)},
            {"Turquesa", ImVec4(.20f,.83f,.76f,1.f)},
            {"Violeta", ImVec4(.69f,.43f,1.f,1.f)},
            {"Ambar", ImVec4(1.f,.67f,.24f,1.f)}
        };
        const float gap = dp(8.f);
        const float width = std::max(dp(1.f), ImGui::GetContentRegionAvail().x);
        const int columns = width >= dp(320.f) ? 2 : 1;
        const float h = dp(56.f);
        const float w = std::max(dp(1.f), (width - gap * (columns - 1)) / columns);
        for (int i = 0; i < 6; ++i) {
            if (i % columns) ImGui::SameLine(0.f, gap);
            ImGui::PushID(i);
            const bool chosen = ImGui::InvisibleButton("##theme_accent", ImVec2(w, h));
            const bool hovered = ImGui::IsItemHovered();
            if (chosen) {
                clr::accent = presets[i].value;
                clr::apply_accent();
                clr::apply_imgui_style();
            }
            const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            auto* dl = ImGui::GetWindowDrawList();
            const bool selected = std::fabs(clr::accent.x - presets[i].value.x) < .025f &&
                                  std::fabs(clr::accent.y - presets[i].value.y) < .025f &&
                                  std::fabs(clr::accent.z - presets[i].value.z) < .025f;
            dl->AddRectFilled(lo, hi, col(hovered ? clr::panel : clr::widget, a), dp(12.f));
            dl->AddRect(lo, hi, col(selected ? clr::accent_light : clr::border_light, a),
                        dp(12.f), 0, selected ? dp(2.f) : dp(1.f));
            const ImVec2 center(lo.x + dp(20.f), lo.y + h * .5f);
            dl->AddCircleFilled(center, dp(8.f), col(presets[i].value, a), 20);
            dl->AddCircle(center, dp(8.f), IM_COL32(190,190,190,200), 20, dp(1.f));
            const ImVec2 text_position(center.x + dp(17.f),
                                       lo.y + (h - ImGui::GetTextLineHeight()) * .5f);
            dl->PushClipRect(ImVec2(text_position.x,lo.y),
                             ImVec2(hi.x - dp(8.f),hi.y),true);
            dl->AddText(text_position, col(clr::text_bright, a), presets[i].label);
            dl->PopClipRect();
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0.f, dp(12.f)));
        colorpick("Cor personalizada", &clr::accent, a);
        ImGui::Dummy(ImVec2(0.f, dp(9.f)));
    }

    static void configs_tab(float a) {
        // Apply results on the UI thread. Crypto and disk I/O run separately.
        profile_async::Result job;
        if (profile_async::take(job)) {
            if (job.ok && job.action == profile_async::Action::Load) {
                profile_store::apply_document(job.loaded);
                profile_store::remember(job.name);
                profile_ui.notice = "Carregado: " + job.name + ".json";
            } else if (job.ok && job.action == profile_async::Action::Save)
                profile_ui.notice = "Salvo: " + job.name + ".json";
            else if (job.ok && job.action == profile_async::Action::Edit)
                profile_ui.notice = "Atualizado: " + job.name + ".json";
            else if (job.ok && job.action == profile_async::Action::Delete) {
                if (profile_store::selected() == job.name) profile_store::active_profile().clear();
                profile_ui.notice = "Excluido: " + job.name + ".json";
            } else profile_ui.notice = "Falha na operacao: " + job.name + ".json";
            profile_ui.reload(job.ok && job.action != profile_async::Action::Delete ? job.name : "", false);
            profile_ui.delete_pending = false;
        }
        const int frame = ImGui::GetFrameCount();
        if (!profile_ui.initialized) {
            profile_ui.initialized = true;
            if (!profile_store::ensure_directory())
                profile_ui.notice = "Pasta /sdcard/VISION-Configs indisponivel. Verifique permissoes.";
            profile_ui.reload(profile_store::selected());
        } else if (frame > profile_ui.last_visible_frame + 1 ||
                   ImGui::GetTime() >= profile_ui.next_rescan) {
            // Scan filenames only: never read/decrypt profiles while drawing the list.
            const bool reopened = frame > profile_ui.last_visible_frame + 1;
            profile_ui.reload();
            if (reopened || !profile_ui.catalog.has_selection())
                profile_ui.delete_pending = false;
        }
        profile_ui.last_visible_frame = frame;

        theme_palette(a);
        group("Config Manager", a, true);
        ImGui::Dummy(ImVec2(0.f, dp(13.f)));

        ImGui::TextColored(clr::text_bright, "Nome da configuracao");
        ImGui::Dummy(ImVec2(0.f, dp(5.f)));
        const float field_h = dp(55.f);
        const float field_w = ImGui::GetContentRegionAvail().x;
        ImGui::InvisibleButton("##profile_name", ImVec2(field_w, field_h));
        const bool field_hovered = ImGui::IsItemHovered();
        const bool open_keyboard = ImGui::IsItemClicked();
        const ImVec2 field_min = ImGui::GetItemRectMin();
        const ImVec2 field_max = ImGui::GetItemRectMax();
        ImDrawList* field_draw = ImGui::GetWindowDrawList();
        field_draw->AddRectFilled(field_min, field_max,
                                  col(field_hovered ? clr::panel : clr::widget, a), dp(20.f));
        field_draw->AddRect(field_min, field_max,
                            col(field_hovered ? clr::accent_light : clr::border_light, a),
                            dp(20.f), 0, dp(field_hovered ? 1.6f : 1.f));
        const char* field_text = profile_ui.filename[0] ? profile_ui.filename
                                                        : "Toque para digitar o nome...";
        field_draw->PushClipRect(ImVec2(field_min.x + dp(14.f), field_min.y),
                                 ImVec2(field_max.x - dp(14.f), field_max.y), true);
        field_draw->AddText(ImVec2(field_min.x + dp(15.f),
                                   field_min.y + (field_h - ImGui::GetTextLineHeight()) * .5f),
                            col(profile_ui.filename[0] ? clr::text_bright : clr::text_dim, a),
                            field_text);
        field_draw->PopClipRect();
        if (open_keyboard) {
            name_keyboard_previous = profile_ui.filename;
            name_keyboard_shift = true;
            name_keyboard_symbols = false;
            ImGui::OpenPopup("##config_virtual_keyboard");
        }
        render_config_keyboard();

        ImGui::Dummy(ImVec2(0.f, dp(12.f)));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, dp(22.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, dp(1.f));
        ImGui::PushStyleColor(ImGuiCol_Button, clr::panel);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, clr::widget);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, clr::accent_dark);
        ImGui::PushStyleColor(ImGuiCol_Border, clr::border_light);
        const float available = ImGui::GetContentRegionAvail().x;
        const float gap = dp(8.f);
        const bool two_rows = available < dp(480.f);
        const int columns = two_rows ? 2 : 4;
        const float width = (available - (columns - 1) * gap) / columns;
        const float height = dp(49.f);
        ImGui::BeginDisabled(profile_async::busy());
        if (profile_action("Save", width, height)) {
            const std::string name = profile_ui.filename;
            if (!profile_store::valid_name(name))
                profile_ui.notice = "Nome invalido. Use letras, numeros, espaco, _ ou -.";
            else if (profile_store::name_taken(name))
                profile_ui.notice = "Este nome ja existe. Escolha outro ou use Edit.";
            else if (profile_async::submit(profile_async::Action::Save, name))
                profile_ui.notice = "Salvando " + name + ".json...";
            else profile_ui.notice = "Nao foi possivel iniciar o salvamento.";
            profile_ui.delete_pending = false;
        }
        ImGui::SameLine(0.f, gap);
        if (profile_action("Load", width, height)) {
            const std::string name = profile_ui.chosen();
            if (name.empty()) profile_ui.notice = "Toque em um arquivo .json para selecionar.";
            else if (profile_async::submit(profile_async::Action::Load, name))
                profile_ui.notice = "Carregando " + name + ".json...";
            else profile_ui.notice = "Nao foi possivel iniciar Load.";
            profile_ui.delete_pending = false;
        }
        if (two_rows) ImGui::Dummy(ImVec2(0.f, gap));
        else ImGui::SameLine(0.f, gap);
        if (profile_action("Edit", width, height)) {
            const std::string name = profile_ui.chosen();
            if (name.empty()) profile_ui.notice = "Selecione um .json antes de editar.";
            else if (profile_async::submit(profile_async::Action::Edit, name))
                profile_ui.notice = "Atualizando " + name + ".json...";
            else profile_ui.notice = "Nao foi possivel iniciar Edit.";
            profile_ui.delete_pending = false;
        }
        ImGui::SameLine(0.f, gap);
        if (profile_action(profile_ui.delete_pending ? "Confirm Delete" : "Delete", width, height)) {
            const std::string name = profile_ui.chosen();
            if (name.empty()) profile_ui.notice = "Selecione um .json antes de excluir.";
            else if (!profile_ui.delete_pending) {
                profile_ui.delete_pending = true;
                profile_ui.notice = "Toque Confirm Delete novamente para excluir " + name + ".json";
            } else {
                if (profile_async::submit(profile_async::Action::Delete, name))
                    profile_ui.notice = "Excluindo " + name + ".json...";
                else profile_ui.notice = "Nao foi possivel iniciar Delete.";
                profile_ui.delete_pending = false;
            }
        }
        ImGui::EndDisabled();
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(2);

        ImGui::Dummy(ImVec2(0.f, dp(19.f)));
        group("Saved Configs", a, true);
        profile_cards(a);
    }

    // -------------------------------------------------------------- chrome --

    // Crisp monochrome vector glyphs; drawn at native UI scale.
    enum class sidebar_icon { aim, esp, misc, skins, streaming, configs };

    static void draw_sidebar_icon(ImDrawList* dl, sidebar_icon icon, ImVec2 c, float s, ImU32 ink) {
        const float r = s * .5f;
        const float stroke = std::max(1.25f, s * .095f);
        const auto pt = [&](float x, float y) { return ImVec2(c.x + x * r, c.y + y * r); };
        switch (icon) {
            case sidebar_icon::aim:
                dl->AddCircle(c, r * .77f, ink, 24, stroke);
                dl->AddCircle(c, r * .37f, ink, 20, stroke);
                dl->AddCircleFilled(c, r * .11f, ink, 12);
                dl->AddLine(pt(-1.1f, 0), pt(-.56f, 0), ink, stroke);
                dl->AddLine(pt(.56f, 0), pt(1.1f, 0), ink, stroke);
                dl->AddLine(pt(0, -1.1f), pt(0, -.56f), ink, stroke);
                dl->AddLine(pt(0, .56f), pt(0, 1.1f), ink, stroke);
                break;
            case sidebar_icon::esp:
                dl->AddBezierCubic(pt(-1.f, 0), pt(-.6f, -.7f), pt(.6f, -.7f), pt(1.f, 0), ink, stroke);
                dl->AddBezierCubic(pt(-1.f, 0), pt(-.6f, .7f), pt(.6f, .7f), pt(1.f, 0), ink, stroke);
                dl->AddCircle(c, r * .42f, ink, 20, stroke);
                dl->AddCircleFilled(pt(.12f, -.12f), r * .16f, ink, 12);
                break;
            case sidebar_icon::misc:
                for (int i = 0; i < 3; ++i) {
                    const float y = (-.72f + i * .72f);
                    dl->AddLine(pt(-.9f, y), pt(.9f, y), ink, stroke);
                    const float knob = i == 1 ? -.4f : (i == 0 ? .32f : .05f);
                    dl->AddCircleFilled(pt(knob, y), r * .21f, IM_COL32(24, 25, 29, 255));
                    dl->AddCircle(pt(knob, y), r * .21f, ink, 12, stroke);
                }
                break;
            case sidebar_icon::skins:
                dl->AddLine(pt(-.4f, -.87f), pt(-.15f, -.98f), ink, stroke);
                dl->AddLine(pt(-.15f, -.98f), pt(.15f, -.98f), ink, stroke);
                dl->AddLine(pt(.15f, -.98f), pt(.4f, -.87f), ink, stroke);
                dl->AddLine(pt(.4f, -.87f), pt(.95f, -.56f), ink, stroke);
                dl->AddLine(pt(.95f, -.56f), pt(.6f, -.07f), ink, stroke);
                dl->AddLine(pt(.6f, -.07f), pt(.42f, -.24f), ink, stroke);
                dl->AddLine(pt(.42f, -.24f), pt(.42f, .98f), ink, stroke);
                dl->AddLine(pt(.42f, .98f), pt(-.42f, .98f), ink, stroke);
                dl->AddLine(pt(-.42f, .98f), pt(-.42f, -.24f), ink, stroke);
                dl->AddLine(pt(-.42f, -.24f), pt(-.6f, -.07f), ink, stroke);
                dl->AddLine(pt(-.6f, -.07f), pt(-.95f, -.56f), ink, stroke);
                dl->AddLine(pt(-.95f, -.56f), pt(-.4f, -.87f), ink, stroke);
                break;
            case sidebar_icon::streaming:
                // Camera body + lens + top viewfinder, rather than a plain dot.
                dl->AddRect(pt(-.95f, -.60f), pt(.95f, .76f), ink, r * .2f, 0, stroke);
                dl->AddRectFilled(pt(-.60f, -.83f), pt(-.15f, -.62f), ink, r * .09f);
                dl->AddCircle(c, r * .43f, ink, 20, stroke);
                dl->AddCircleFilled(pt(.62f, -.38f), r * .10f, ink, 12);
                break;
            case sidebar_icon::configs:
                dl->AddCircle(c, r * .69f, ink, 24, stroke);
                dl->AddCircle(c, r * .27f, ink, 20, stroke);
                for (int i = 0; i < 8; ++i) {
                    const float angle = (3.14159265f / 4.f) * i;
                    const float cs = std::cos(angle), sn = std::sin(angle);
                    dl->AddLine(pt(cs * .79f, sn * .79f), pt(cs * 1.05f, sn * 1.05f), ink, stroke * 1.65f);
                }
                break;
        }
    }

    static sidebar_icon tab_icon(int idx) {
        switch (idx) {
            case 0: return sidebar_icon::aim;
            case 1: return sidebar_icon::esp;
            case 2: return sidebar_icon::misc;
            case 3: return sidebar_icon::skins;
            case 4: return sidebar_icon::streaming;
            default: return sidebar_icon::configs;
        }
    }

    static void draw_sidebar_user(ImDrawList* dl, ImVec2 smin, ImVec2 smax, float a) {
        const float card_h = dp(72.f);
        const float version_h = fh;
        const float x = smin.x + dp(10.f);
        const float w = sw - dp(20.f);
        const float y = smax.y - version_h - card_h - dp(14.f);
        ImVec2 p0(x, y), p1(x + w, y + card_h);
        dl->AddRectFilled(p0, p1, col(clr::bg_two, a), rad::tab);
        dl->AddRect(p0, p1, col(clr::border_light, a), rad::tab);

        const ImVec2 av(x + dp(28.f), y + card_h * 0.5f);
        dl->AddCircleFilled(av, dp(18.f), col(clr::accent_dark, a));
        dl->AddCircle(av, dp(18.f), col(clr::accent_light, a), 0, 1.4f);
        ImGui::PushFont(fontBold);
        const char* letter = "V";
        ImVec2 ls = ImGui::CalcTextSize(letter);
        dl->AddText(ImVec2(av.x - ls.x * 0.5f, av.y - ls.y * 0.5f), col(clr::text_bright, a), letter);
        ImGui::PopFont();

        ImGui::PushFont(fontMedium);
        const char* user = "VISION User";
        const char* role = "Premium";
        dl->AddText(ImVec2(x + dp(56.f), y + dp(16.f)), col(clr::text_bright, a), user);
        dl->AddText(ImVec2(x + dp(56.f), y + dp(40.f)), col(clr::text_dim, a), role);
        ImGui::PopFont();

        const ImVec2 dot(p1.x - dp(18.f), y + card_h * 0.5f);
        dl->AddCircleFilled(dot, dp(4.f), col(clr::accent_light, a));
    }

    static void draw_logo(ImDrawList* dl, ImVec2 smin, float a) {
        // No backing plate: the artwork ships with a real alpha channel, so it
        // sits straight on the sidebar.
        const float box = dp(126.f);
        const float cx = smin.x + sw * 0.5f;
        const float top = smin.y + dp(16.f);

        int iw = 0, ih = 0;
        ImTextureID logo = preview::assets::texture("logo.png", &iw, &ih);
        if (logo && iw > 0 && ih > 0) {
            const float scale = box / (float)(iw > ih ? iw : ih);
            const float dw = iw * scale, dh = ih * scale;
            ImVec2 a0(cx - dw * 0.5f, top + (box - dh) * 0.5f);
            dl->AddImage(logo, a0, ImVec2(a0.x + dw, a0.y + dh),
                         ImVec2(0, 0), ImVec2(1, 1), col(clr::logo_tint, a));
        } else {
            ImGui::PushFont(fontBold);
            ImVec2 ts = ImGui::CalcTextSize("VISION");
            dl->AddText(ImVec2(cx - ts.x * 0.5f, top + (box - ts.y) * 0.5f), col(clr::accent_light, a), "VISION");
            ImGui::PopFont();
        }

        ImGui::PushFont(fontMedium);
        {
            char _eb[64];
            license::format_remaining(_eb, sizeof(_eb));
            ImU32 ec = (license::remaining() < 3600)
                ? col(clr::text_bright, a)
                : col(clr::text_bright, a);
            ImVec2 es = ImGui::CalcTextSize(_eb);
            dl->AddText(ImVec2(cx - es.x * 0.5f, top + box + dp(10.f)), ec, _eb);
        }
        ImGui::PopFont();
    }

    static void subtabs(ImDrawList* dl, ImVec2 amin, ImVec2 amax, float a) {
        const int n = subtab_count(tab);
        if (n <= 0) return;

        // Left-aligned, evenly spaced; the reference does not stretch them
        // across the full width.
        float pad = dp(14.f);
        float tw = dp(220.f);
        if (amin.x + pad + tw * n > amax.x) tw = (amax.x - amin.x - pad * 2) / n;

        for (int i = 0; i < n; i++) {
            float tx = amin.x + pad + i * tw;
            float ty = amin.y + dp(4.f);
            float w = tw - dp(4.f);
            float h = sth - 8.f;

            ImVec2 tmin(tx, ty);
            ImVec2 tmax(tx + w, ty + h);

            bool sel = (stab == i);
            bool hov = ImGui::IsMouseHoveringRect(tmin, tmax);

            float sa = anim("st_" + std::to_string(i), sel ? 1.f : 0.f, 14.f);
            float ha = anim("sth_" + std::to_string(i), hov && !sel ? 0.4f : 0.f, 14.f);

            if (sa > 0.01f) {
                dl->AddRectFilled(tmin, tmax, col(clr::panel, sa * a), rad::tab);
                dl->AddRect(tmin, tmax, col(clr::border_light, sa * a), rad::tab);
            } else if (ha > 0.01f) {
                dl->AddRectFilled(tmin, tmax, col(clr::panel, ha * a * 0.5f), rad::tab);
            }

            ImVec4 tcol = anim_col("stt_" + std::to_string(i), sel ? clr::text : clr::text_dim, 14.f);

            ImGui::PushFont(fontMedium);
            const char* label = subtab_name(tab, i);
            ImVec2 tsz = ImGui::CalcTextSize(label);
            float lx = tx + (w - tsz.x) * 0.5f;
            dl->AddText(ImVec2(lx, ty + (h - tsz.y) * 0.5f), col(tcol, a), label);
            ImGui::PopFont();

            // The reference marks the active subtab with a short hairline
            // under the word itself, not with a filled pill.
            if (sa > 0.01f)
                dl->AddLine(ImVec2(lx, tmax.y - 2.f), ImVec2(lx + tsz.x, tmax.y - 2.f),
                            col(clr::text, sa * a), 1.5f);

            if (hov && ImGui::IsMouseClicked(0) && !popup() && !tsw && stab != i) {
                ttab = tab;
                tstab = i;
                tsw = true;
            }
        }
    }

    void render() {
        vision::streaming::poll();
        static bool style_loaded=false;
        static bool style_dirty=false;
        static bool aim_dirty=false;
        static double style_change_at=0.;
        static double aim_change_at=0.;
        static std::string style_snapshot;
        static std::string aim_snapshot;
        if (!style_loaded) {
            esp_style_prefs::load(esp_style_prefs::active_file());
            aim_prefs::load(aim_prefs::active_file());
            style_snapshot=esp_style_prefs::serialize();
            aim_snapshot=aim_prefs::serialize();
            style_loaded=true;
        }
        clr::apply_accent();
        clr::apply_imgui_style();
        // Draw the bar AFTER the menu so its touch window has foreground priority.
        // g_open is consumed from the preceding frame (one-frame animation latency).
        float dt = ImGui::GetIO().DeltaTime;
        ma = lrp(ma, bar::g_open ? 1.f : 0.f, ImClamp(12.f * dt, 0.f, 1.f));

        if (ma > 0.01f) {
            ImDrawList* bg = ImGui::GetBackgroundDrawList();
            int da = (int)(200 * ma * bar::game_alpha());
            bg->AddRectFilled(ImVec2(0, 0), ImVec2(g_sw, g_sh), IM_COL32(0, 0, 0, da));
        }

        if (ma < 0.01f) { bar::render(); return; }

        tick();

        const ImGuiIO& frame_io = ImGui::GetIO();
        const float vw = ImMax(1.f, frame_io.DisplaySize.x > 0.f
                                         ? ImMin(g_sw, frame_io.DisplaySize.x) : g_sw);
        const float vh = ImMax(1.f, frame_io.DisplaySize.y > 0.f
                                         ? ImMin(g_sh, frame_io.DisplaySize.y) : g_sh);
        const responsive::Layout layout = responsive::compute(vw, vh, cfg::menu::show_preview);
        const bool show_card = layout.show_preview;
        const float scale = layout.scale;
        ui_scale = scale;
        S = 2.5f * scale;
        mw = layout.menu_width; mh = layout.menu_height;
        sw = layout.sidebar_width; fh = layout.footer_height;
        sth = layout.tab_strip_height; logo_h = layout.logo_height;
        card_w = layout.preview_width; card_gap = layout.preview_gap;

        if (tsw) {
            ta = lrp(ta, 0.f, ImClamp(18.f * dt, 0.f, 1.f));
            if (ta < 0.05f) {
                tab = ttab;
                stab = tstab;
                tsw = false;
                scr_tgt = 0.f;
                scr_cur = 0.f;
            }
        } else {
            ta = lrp(ta, 1.f, ImClamp(14.f * dt, 0.f, 1.f));
        }

        float ca = ma * ta;
        content_alpha = 1.f;

        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ma);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, rad::window);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));

        ImVec2 wsz(mw, mh);
        // The menu plus the card is the real footprint, so the pair is centred
        // together instead of leaving the card hanging off the screen edge.
        const float pair_w = mw + (show_card ? card_gap + card_w : 0.f);
        ImGui::SetNextWindowSize(wsz, ImGuiCond_Always);
        // Centre on viewport changes; a stale saved position
        // must not leave the panel outside the display after rotation/DPI changes.
        static ImVec2 user_offset(0.f, 0.f);
        static ImVec2 last_view(0.f, 0.f);
        if (last_view.x != vw || last_view.y != vh) {
            user_offset = ImVec2(0.f, 0.f);
            drag = false;
            last_view = ImVec2(vw, vh);
        }
        ImVec2 center(ImMax(0.f, (vw - pair_w) * 0.5f), layout.default_y());
        ImVec2 panel_pos(ImClamp(center.x + user_offset.x, 0.f, ImMax(0.f, vw - pair_w)),
                         ImClamp(center.y + user_offset.y, layout.top_margin, layout.max_drag_y()));
        ImGui::SetNextWindowPos(panel_pos, ImGuiCond_Always);

        ImGuiWindowFlags wf = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove;

        if (ImGui::Begin("##m", nullptr, wf)) {
            ImGui::SetWindowFontScale(scale);
            ImVec2 wp = ImGui::GetWindowPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImGuiIO& io = ImGui::GetIO();
            ImVec2 mp = io.MousePos;

            shadow(wp, wsz, ma);

            dl->AddRectFilled(wp, ImVec2(wp.x + wsz.x, wp.y + wsz.y), col(clr::bg, ma), rad::window);
            dl->AddRect(wp, ImVec2(wp.x + wsz.x, wp.y + wsz.y), col(clr::border_light, ma), rad::window, 0, 1.5f);

            // ---- close (X) button top-right ---------------------------------
            // Touch fix: Android touch handler sets MousePos only while
            // MouseDown[0] is true (Touch.cpp:110).  On a fast tap the
            // first frame with MouseDown may still carry the PREVIOUS
            // touch position, so IsMouseClicked(0) fires with stale
            // coordinates.  Instead we detect the touch-up (release)
            // inside the button rect — the position is guaranteed
            // correct during the down phase that preceded it.
            static bool close_btn_hit = false;
            static bool close_btn_was_down = false;   // manual edge detect
            {
                const float btn_sz = dp(38.f);
                const float btn_pad = dp(8.f);
                ImVec2 bmin(wp.x + wsz.x - btn_sz - btn_pad, wp.y + btn_pad);
                ImVec2 bmax(bmin.x + btn_sz, bmin.y + btn_sz);
                ImVec2 bc((bmin.x + bmax.x) * 0.5f, (bmin.y + bmax.y) * 0.5f);

                bool touching = io.MouseDown[0];
                bool xhov = touching &&
                             (mp.x >= bmin.x && mp.x <= bmax.x &&
                              mp.y >= bmin.y && mp.y <= bmax.y);
                close_btn_hit = xhov;
                float xa = anim("close_x_h", xhov ? 1.f : 0.f, 16.f);

                if (xa > 0.01f)
                    dl->AddRectFilled(bmin, bmax, col(clr::panel, ma * xa * 0.8f), 6.f);

                const float cs = dp(7.f);
                ImU32 xc = col(xhov ? clr::text_bright : clr::text_dim, ma);
                dl->AddLine(ImVec2(bc.x - cs, bc.y - cs), ImVec2(bc.x + cs, bc.y + cs), xc, 2.f);
                dl->AddLine(ImVec2(bc.x + cs, bc.y - cs), ImVec2(bc.x - cs, bc.y + cs), xc, 2.f);

                // Close on release: finger was down inside button last
                // frame, now lifted.  Also accept down-inside as a
                // fallback (hold 2+ frames then release anywhere).
                if (!touching && close_btn_was_down && !popup()) {
                    bar::request_close();
                }
                close_btn_was_down = xhov;  // true only while touching inside rect
            }

            // ---- sidebar: logo, expire, tabs, version -----------------------
            ImVec2 smin(wp.x + dp(2.f), wp.y + dp(2.f));
            ImVec2 smax(wp.x + sw, wp.y + wsz.y - dp(2.f));

            dl->AddRectFilled(smin, smax, col(clr::sidebar, ma), rad::window, ImDrawFlags_RoundCornersLeft);
            dl->AddLine(ImVec2(smax.x, smin.y + dp(10.f)), ImVec2(smax.x, smax.y - dp(10.f)), col(clr::border, ma));

            draw_logo(dl, smin, ma);
            const ImVec2 search_top(smin.x + dp(10.f), smin.y + logo_h + dp(4.f));
            render_search_bar(dl, search_top, sw - dp(20.f), ma);

            const float tsy = search_top.y + dp(sidebar_metrics::search_height +
                                                  sidebar_metrics::search_tab_gap);
            const float th = dp(sidebar_metrics::tab_height);
            const float tg = dp(sidebar_metrics::tab_gap);

            for (int i = 0; i < tc; i++) {
                float ty = tsy + i * (th + tg);
                float tx = smin.x + dp(6.f);
                float tw = sw - dp(14.f);

                ImVec2 tmin(tx, ty);
                ImVec2 tmax(tx + tw, ty + th);

                bool sel = (tab == i);
                bool hov = ImGui::IsMouseHoveringRect(tmin, tmax);

                float sa = anim("t_" + std::to_string(i), sel ? 1.f : 0.f, 14.f);
                float ha = anim("th_" + std::to_string(i), hov && !sel ? 0.4f : 0.f, 14.f);

                if (sa > 0.01f) {
                    dl->AddRectFilled(tmin, tmax, col(clr::panel, sa * ma), rad::tab);
                    dl->AddRect(tmin, tmax, col(clr::border_light, sa * ma), rad::tab);
                } else if (ha > 0.01f) {
                    dl->AddRectFilled(tmin, tmax, col(clr::panel, ha * ma * 0.5f), rad::tab);
                }

                ImVec4 ttc = anim_col("tt_" + std::to_string(i), sel ? clr::text : clr::text_dim, 14.f);

                const float icon_size = dp(sidebar_metrics::icon_size);
                const ImVec2 ic(tx + dp(sidebar_metrics::icon_center_x), ty + th * 0.5f);
                draw_sidebar_icon(dl, tab_icon(i), ic, icon_size, col(ttc, ma));

                ImGui::PushFont(fontMedium);
                float ny = ty + (th - (fontMedium->FontSize * scale)) * 0.5f;
                dl->AddText(ImVec2(tx + dp(sidebar_metrics::label_x), ny), col(ttc, ma), tabs[i]);
                ImGui::PopFont();

                if (hov && ImGui::IsMouseClicked(0) && ma > 0.5f && !tsw) {
                    if (!popup() && tab != i) {
                        ttab = i;
                        tstab = 0;
                        tsw = true;
                    }
                    close();
                }
            }

            draw_sidebar_user(dl, smin, smax, ma);
            ImGui::PushFont(fontDesc);
            dl->AddText(ImVec2(smin.x + dp(18.f), smax.y - fh + (fh - (fontDesc->FontSize * scale)) * 0.5f),
                        col(clr::text_dim, ma), kVersion);
            ImGui::PopFont();

            // ---- content ----------------------------------------------------
            float csx = wp.x + sw + dp(1.f);
            float cex = wp.x + wsz.x - dp(2.f);

            const bool has_sub = subtab_count(tab) > 0;
            ImVec2 stmin(csx, wp.y + dp(2.f));
            ImVec2 stmax(cex, stmin.y + (has_sub ? sth : dp(10.f)));

            if (has_sub) {
                dl->AddLine(ImVec2(stmin.x + dp(14.f), stmax.y), ImVec2(stmax.x - dp(14.f), stmax.y), col(clr::border, ma));
                subtabs(dl, stmin, stmax, ma);
            }

            float cp = dp(14.f);
            float sbw = dp(20.f);
            float sbg = dp(10.f);

            content_w = cex - csx - cp * 2 - sbg - sbw;

            float cw = content_w;
            float csy = stmax.y + cp;
            float ch = (wp.y + wsz.y - 2) - csy - cp;

            ImVec2 cpos = ImVec2(csx + cp, csy);
            ImVec2 cmax = ImVec2(cpos.x + cw, cpos.y + ch);

            ImGui::SetCursorScreenPos(cpos);

            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ca);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
            ImGui::PushClipRect(cpos, cmax, true);

            content_alpha = ta;

            ImGui::BeginChild("##c", ImVec2(cw, ch), false, ImGuiWindowFlags_NoScrollbar);

            float sm = ImGui::GetScrollMaxY();

            bool chov = ImGui::IsMouseHoveringRect(cpos, cmax);
            if (chov && !popup()) {
                float wh = io.MouseWheel;
                if (wh != 0.f) scr_tgt -= wh * dp(60.f);
            }
            scr_tgt = ImClamp(scr_tgt, 0.f, ImMax(sm, 0.f));

            scr_cur = lrp(scr_cur, scr_tgt, ImClamp(16.f * dt, 0.f, 1.f));
            if (fabsf(scr_cur - scr_tgt) < 0.5f) scr_cur = scr_tgt;

            ImGui::SetScrollY(scr_cur);

            switch (tab) {
                case 0: aim_tab(ma); break;
                case 1: visuals_tab(ma); break;
                case 2: misc_tab(ma); break;
                case 3: coming_soon(ma); break;
                case 4: streaming_tab(ma); break;
                case 5: configs_tab(ma); break;
                            }

            sm = ImGui::GetScrollMaxY();
            scr_tgt = ImClamp(scr_tgt, 0.f, ImMax(sm, 0.f));

            ImGui::EndChild();
            ImGui::PopClipRect();
            ImGui::PopStyleColor(1);
            ImGui::PopStyleVar(2);

            float sbx = cmax.x + sbg;
            float sby = cpos.y;
            float sbh = ch;

            if (sm > 0.f) {
                float cxm = sbx + sbw * 0.5f;
                dl->AddLine(ImVec2(cxm, sby + 4.f), ImVec2(cxm, sby + sbh - 4.f), col(clr::border, ma), 2.f);

                float sr = ch / (ch + sm);
                float gh = ImMax(sbh * sr, dp(40.f));
                float sn = scr_tgt / sm;
                float gy = sby + (sbh - gh) * sn;

                dl->AddRectFilled(ImVec2(cxm - 2.f, gy), ImVec2(cxm + 2.f, gy + gh), col(clr::accent_dark, ma * 0.9f), 2.f);

                float sb_hitbox_pad = dp(30.f);
                ImRect sbr(ImVec2(sbx - sb_hitbox_pad, sby), ImVec2(sbx + sbw + dp(10.f), sby + sbh));
                bool sbhov = ImGui::IsMouseHoveringRect(sbr.Min, sbr.Max);
                static bool sbd = false;
                static float sbds = 0.f;

                if (sbhov && ImGui::IsMouseClicked(0) && !popup()) {
                    sbd = true;
                    sbds = mp.y - gy;
                }
                if (!ImGui::IsMouseDown(0)) sbd = false;

                if (sbd && sm > 0.f) {
                    float nn = ImClamp((mp.y - sbds - sby) / (sbh - gh), 0.f, 1.f);
                    scr_tgt = nn * sm;
                    scr_cur = scr_tgt;
                }
            }

            // ---- preview card ------------------------------------------------
            ImVec2 card_pos(wp.x + wsz.x + card_gap, wp.y);
            ImRect card_rect(card_pos, ImVec2(card_pos.x + card_w, card_pos.y + mh));
            if (show_card) {
                shadow(card_pos, ImVec2(card_w, mh), ma);
                // The preview is outside the menu's ImGui window bounds.
                // Register a separate interactive window so Android touches
                // can be captured there, rather than drawing a dead card.
                ImGui::SetNextWindowPos(card_pos, ImGuiCond_Always);
                ImGui::SetNextWindowSize(ImVec2(card_w, mh), ImGuiCond_Always);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
                const ImGuiWindowFlags preview_flags =
                    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                    ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoCollapse;
                if (ImGui::Begin("##esp-preview-touch", nullptr, preview_flags)) {
                    ImGui::InvisibleButton("##esp-preview-area", ImVec2(card_w, mh));
                    preview::draw_card(card_pos, ImVec2(card_w, mh), ma, true);
                }
                ImGui::End();
                ImGui::PopStyleVar();
            }

            // ---- window drag --------------------------------------------------
            bool inm = (mp.x >= wp.x && mp.x <= wp.x + wsz.x && mp.y >= wp.y && mp.y <= wp.y + wsz.y);

            if (inm && !popup() && ImGui::IsMouseClicked(0)) {
                bool ont = false;
                for (int i = 0; i < tc; i++) {
                    float ty = tsy + i * (th + tg);
                    float tx = smin.x + dp(6.f);
                    float tw = sw - dp(14.f);
                    if (mp.x >= tx && mp.x <= tx + tw && mp.y >= ty && mp.y <= ty + th) { ont = true; break; }
                }

                bool inst = (has_sub && mp.y >= stmin.y && mp.y <= stmax.y && mp.x >= stmin.x);
                bool inca = (mp.x >= cpos.x && mp.x <= cmax.x && mp.y >= cpos.y && mp.y <= cmax.y);
                bool insb = (mp.x >= sbx - dp(30.f) && mp.x <= sbx + sbw + dp(10.f) && mp.y >= sby && mp.y <= sby + sbh);

                if (!ont && !inca && !insb && !inst && !search_bar_hovered && !close_btn_hit) {
                    drag = true;
                    doff = ImVec2(mp.x - wp.x, mp.y - wp.y);
                }
            }

            if (drag) {
                if (ImGui::IsMouseDown(0)) {
                    ImVec2 np = ImVec2(mp.x - doff.x, mp.y - doff.y);
                    // Keep the card on screen too: it rides along to the right.
                    np.x = ImClamp(np.x, 0.f, ImMax(0.f, vw - pair_w));
                    np.y = ImClamp(np.y, layout.top_margin, layout.max_drag_y());
                    user_offset = ImVec2(np.x - center.x, np.y - center.y);
                    ImGui::SetWindowPos("##m", np);
                } else {
                    drag = false;
                }
            }

            if (popup()) drag = false;
            (void)card_rect;
            render_search_popup();
        }
        ImGui::End();
        ImGui::PopStyleColor(1);
        ImGui::PopStyleVar(4);

        // Debounced auto-save after a colour/slider/toggle change.
        const std::string current_style=esp_style_prefs::serialize();
        if (current_style != style_snapshot) {
            style_snapshot=current_style;
            style_change_at=ImGui::GetTime();
            style_dirty=true;
        }
        if (style_dirty && ImGui::GetTime()-style_change_at > 0.6) {
            if (esp_style_prefs::save(esp_style_prefs::active_file())) style_dirty=false;
        }
        const std::string current_aim = aim_prefs::serialize();
        if (current_aim != aim_snapshot) {
            aim_snapshot = current_aim;
            aim_change_at = ImGui::GetTime();
            aim_dirty = true;
        }
        if (aim_dirty && ImGui::GetTime() - aim_change_at > 0.6) {
            if (aim_prefs::save(aim_prefs::active_file())) aim_dirty = false;
        }
        popups();
        bar::render();
    }
}
