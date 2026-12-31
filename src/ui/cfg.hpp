
// ================================================================================
// Origin: @imguisource_bot
// Community:
//  - ImGui Source: @ImGui_Source_FIXNEY
//  - shit src: @il2cpp_src
// ================================================================================

#pragma once
#include "imgui.h"

namespace cfg {

// Options wired to src/func/visuals.cpp.
namespace esp {
    inline bool box = false;
    inline bool health = false;
    inline bool distance = false;
    inline bool weapon = false;
    inline bool bomber = false;
    inline bool target_line = false;
    inline bool snapline = false;
    inline bool headdot = false;
    inline bool skeleton = false;
    inline bool box_3d = false;
    inline bool offscreen = false;
    inline bool skeleton_joints = false;
    inline bool floating_damage = false;
    inline bool damage_marker = false;
    inline bool china_hat = false;
    inline bool target_highlight = false;
    inline float hat_radius = .28f;
    inline ImVec4 hat_col = ImVec4(1.f, .28f, .28f, .8f);
    inline ImVec4 damage_col = ImVec4(1.f, 0.28f, 0.28f, 1.f);
    inline float arrow_radius = 42.f; // Percent of half screen dimensions.
    inline float joint_radius = 2.6f;
    inline float box_3d_width = 1.5f;
    inline ImVec4 box_3d_col = ImVec4(0.85f,0.85f,0.85f,1.f);
    inline ImVec4 arrow_col = ImVec4(1.f,0.68f,0.32f,1.f);
    inline ImVec4 joint_col = ImVec4(0.92f,0.92f,1.f,1.f);
    inline ImVec4 skeleton_col = ImVec4(0.85f,0.85f,0.85f,1.f);
    // Activation is session-only; a saved style must never enable ESP on boot.
    inline void disable_all() {
        box = health = distance = weapon = bomber = false;
        target_line = snapline = headdot = skeleton = false;
        box_3d = offscreen = skeleton_joints = false;
        floating_damage = damage_marker = false;
        china_hat = target_highlight = false;
    }
    inline ImVec4 target_line_col = ImVec4(122/255.f, 58/255.f, 64/255.f, 1.f);
    inline int box_type = 0;        // 0=Box 1=Corner 2=Filled
    inline int line_origin = 0;     // 0=Baixo 1=Topo 2=Centro
    inline float box_rounding = 0.f;
    inline float max_dist = 600.f;
    // Sampled from the reference screenshot's pills.
    inline ImVec4 box_col      = ImVec4(1.f, 1.f, 1.f, 1.f);
    inline ImVec4 health_col   = ImVec4( 90/255.f, 165/255.f, 108/255.f, 1.f);
    inline ImVec4 distance_col = ImVec4(114/255.f, 114/255.f, 114/255.f, 1.f);
    inline ImVec4 weapon_col   = ImVec4(122/255.f, 150/255.f, 180/255.f, 1.f);
}

// ESP gradient & glow (ported from Wolsaw)
namespace esp_extra {
    inline bool   gradient       = false;
    inline ImVec4 grad_near      = ImVec4(214/255.f, 214/255.f, 214/255.f, 1.f);
    inline ImVec4 grad_far       = ImVec4(114/255.f, 114/255.f, 114/255.f, 1.f);
    inline bool   glow           = false;
    inline float  glow_size      = 8.f;
    inline float  glow_alpha     = 0.40f;
}

// Style values used by the live ESP renderer and the preview card.
namespace esp_style {
    // Editable positions relative to each actor's bounding box. The same
    // coordinates are used by the preview and the live renderer.
    struct Offset { float x = 0.f, y = 0.f; };
    inline Offset box_pos{}, health_pos{}, distance_pos{};
    inline Offset weapon_pos{}, bomber_pos{}, head_dot_pos{}, snapline_pos{};
    inline Offset target_line_pos{};
    inline float opacity = 1.f;
    inline float box_thickness = 1.4f;
    inline float corner_ratio = 0.25f;
    inline float health_width = 3.f;
    inline float health_gap = 6.f;
    inline bool health_gradient = true;
    inline bool health_loss_trail = false;
    inline float distance_scale = 1.f;
    inline float icon_scale = 1.f;
    inline float snapline_thickness = 1.5f;
    inline float head_dot_scale = 1.f;
    inline float target_line_thickness = 1.5f;
    inline ImVec4 snapline_col = ImVec4(0.85f, 0.85f, 0.85f, 1.f);
    inline ImVec4 head_dot_col = ImVec4(0.85f, 0.85f, 0.85f, 1.f);

    inline void reset() {
        box_pos = health_pos = distance_pos = Offset{};
        weapon_pos = bomber_pos = head_dot_pos = snapline_pos = Offset{};
        target_line_pos = Offset{};
        opacity = 1.f;
        box_thickness = 1.4f; corner_ratio = 0.25f;
        health_width = 3.f; health_gap = 6.f; health_gradient = true; health_loss_trail = false;
        distance_scale = icon_scale = 1.f;
        snapline_thickness = target_line_thickness = 1.5f;
        head_dot_scale = 1.f;
        snapline_col = ImVec4(0.85f, 0.85f, 0.85f, 1.f);
        head_dot_col = ImVec4(0.85f, 0.85f, 0.85f, 1.f);
    }
}

namespace world {
    inline bool bomb_timer = false;
}

// Live Aimbot controls. Only these settings affect the existing camera aim path.
namespace aim {
    inline bool enabled = false;
    inline bool fire_check = false;      // arm on validated magazine decrease
    inline bool visible_check = false;  // only aim through verified clear line-of-sight
    inline bool draw_fov = false;
    inline bool sticky_target = true;
    inline bool require_bone = false;   // Vision fallback when rig point is unavailable
    inline float fov = 30.f;             // angular radius, degrees
    inline float max_dist = 300.f;       // world units from the local player
    inline float smooth_ms = 100.f;      // VibeHack interpolation, milliseconds
    inline float fov_thickness = 1.5f;
    inline int bone = 0;                // legacy single-target setting for old profiles
    inline int bone_mask = 1;           // four target regions, bit 0=head (nonzero)
    inline int target_mode = 0;         // 0=FOV 1=HP 2=Distance
    inline ImVec4 fov_col = ImVec4(214/255.f, 214/255.f, 214/255.f, 1.f);

    inline void reset() {
        enabled = false;
        fire_check = false;
        visible_check = false;
        draw_fov = false;
        sticky_target = true;
        require_bone = false;
        fov = 30.f;
        max_dist = 300.f;
        smooth_ms = 100.f;
        fov_thickness = 1.5f;
        bone = 0;
        bone_mask = 1;
        target_mode = 0;
        fov_col = ImVec4(214/255.f, 214/255.f, 214/255.f, 1.f);
    }
}

// Curtis synchronized-shot settings; independent of camera Aimbot.
namespace silent {
    inline bool enabled = false;
    inline bool visible_check = false;
    inline float fov = 20.f;
    inline float max_dist = 300.f;
    inline int bone_mask = 1;
    inline void reset() {
        enabled = false;
        visible_check = false;
        fov = 20.f;
        max_dist = 300.f;
        bone_mask = 1;
    }
}

namespace chams {
    inline bool enabled = false;
    inline int style = 1; // Flat, shaded, outline glow, wireframe
    inline float opacity = 65.f;
    inline float range = 600.f;
    inline ImVec4 color = ImVec4(1.f, .18f, .18f, 1.f);
    inline bool visible_color_enabled = false;
    inline ImVec4 visible_color = ImVec4(.25f,1.f,.35f,1.f);
    inline float render_scale = 40.f;
}

namespace recoil {
    // Existing native recoil writer; disabled by default.
    inline bool no_recoil = false;
}

namespace exploits {
    // Camera-only mode (1.0.198+). No serializer hooks are installed.
    inline bool anti_aim = false;
    inline int anti_aim_yaw_mode = 2; // backward / jitter / spin / none / sway / random / three-way / step spin
    inline int anti_aim_pitch_mode = 0; // camera / up / down / level / up-down / smooth
    inline float anti_aim_yaw_offset = 0.f;
    inline float anti_aim_spin_speed = 360.f;
    inline float anti_aim_jitter = 65.f;
    inline float anti_aim_jitter_hz = 8.f;
    inline bool third_person = false;
    inline float third_person_distance = 3.f;
    inline float third_person_height = 0.35f;
    inline float third_person_shoulder = 0.f;
}

namespace movement {
    inline bool bunny_hop = false;
    inline bool auto_strafe = false;
    inline int activation = 1; // 0: hold jump, 1: while moving
    inline int strafe_mode = 1; // 0: camera direction, 1: automatic
    inline float minimum_speed = 4.f; // metres per second
    inline float strength = 100.f; // percent
}
namespace peeker {
    inline bool enabled = false;
    inline bool repeat = true;
    inline float distance = 1.2f; // metres
    inline float hold_ms = 500.f;
    inline float delay_ms = 150.f;
}

// Camera reconstruction. The native Camera matrices are not reachable on this
// build (the targeted lookup reports candidates=0), so the view is rebuilt
// from the local controller's transforms. Which rotation actually matches the
// rendered camera during recoil is not settled, so it is selectable live
// instead of hardcoded.
namespace camera {
    // 0 = view state (eir:view+0x10, the aim input)
    // 1 = the pivot transform's own world rotation
    // 2 = weapon hit transform (nrk+0x48)
    inline int rotation_source = 0;
    inline int pivot = 0;            // 0 = yjp.lotd, 1 = yjp.iohk
    inline float fov = 60.f;         // degrees, vertical
    inline float eye_height = 1.60f; // metres above the pivot
}

namespace ambient {
    inline bool rain = false;
    inline bool snow = false;
    inline int rain_count = 48;
    inline int snow_count = 54;
    inline float rain_opacity = .35f;
    inline float snow_opacity = .65f;
}
namespace radar {
    inline bool enabled = false;
    inline int style = 0; // 0=round, 1=square, 2=arrows
    inline float size = 160.f;
    inline float range = 60.f; // metres
}

namespace cinematic {
    inline bool night = false;
    inline bool vignette = false;
    inline float darkness = 35.f;
    inline float edge_strength = 35.f;
    inline ImVec4 tint = ImVec4(.04f, .07f, .16f, 1.f);
}
namespace hud {
    inline bool fps = false;
}
namespace crosshair {
    inline bool enabled = false;
    inline bool dot = false;
    inline bool outline = true;
    inline float size = 12.f;
    inline float gap = 4.f;
    inline float width = 1.5f;
    inline ImVec4 color = ImVec4(.8f, .9f, 1.f, 1.f);
}
namespace menu {
    inline bool show_preview = true;
    inline int waifu = 0;
}

// MISC > RAGE. Automatic Fire is a scoped trigger action, not a shot hook.
// The Curtis Rage Anti Aim controls were UI-only in the supplied source;
// the available VISION adapter changes the local camera, not network commands.
namespace trigger {
    inline bool enabled = false;
    inline bool visible_check = true;
    inline bool head_only = false; // Legacy setting; unused by visible-player mode
    inline float confirm_ms = 0.f; // Legacy setting; firing has no confirmation delay
    inline float cooldown_ms = 250.f;
    inline float max_dist = 180.f;
    inline float margin_px = 1.f;
    inline float tap_x = 85.f;
    inline float tap_y = 55.f;
    inline void reset() {
        enabled = false;
        visible_check = true;
        head_only = false;
        confirm_ms = 0.f;
        cooldown_ms = 250.f;
        max_dist = 180.f;
        margin_px = 1.f;
        tap_x = 85.f;
        tap_y = 55.f;
    }
}

} // namespace cfg

namespace cfg::skins {
    // Session-only activation; cosmetic choices are stored in skin-selection.cfg.
    inline bool enabled = false;
    inline int active_skin_id = 0;
}
