
// ================================================================================
// -----------------[ TELEGRAM SOURCE ]-----------------
// * BOT:     t.me/imguisource_bot
// * CHANNEL: t.me/ImGui_Source_FIXNEY (ImGui Source)
// * CH 2:    t.me/il2cpp_src (shit src)
// -----------------------------------------------------
// ================================================================================

#pragma once

#include "imgui.h"
#include "../other/vector3.h"
#include "../game/game.hpp"   // matrix
#include <vector>

namespace visuals {
    // Safe to call from the UI watchdog thread. Diagnostic only.
    const char* work_stage_name();
    void draw(bool render_overlay = true, bool low_detail = false);
    void draw_skeleton_overlay(); // Submit deferred rig lines after the chams pass
    void set_remote_sampling_allowed(bool allowed);  // UI thread: pause remote ESP jobs when occluded
    void stop_async();  // joins the ESP reader before a PID/lib remap or exit
    void dbox(const ImVec2& t, const ImVec2& b, float a, ImU32 override_col = 0);
    void dhp(int hp, const ImVec2& t, const ImVec2& b, float box_h, float a);
    // box_top: the name is drawn above it.
    void ddist(float dist, float x, float y, float sz, float a);
    void dweapon(const char* weapon, float cx, float y, float sz, float a);
    void dwicon(char icon, float cx, float y, float sz, float a);
    void draw_text_outlined(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text);

    // ---- Shared scan data for aimbot (same scan as ESP, zero extra reads) ----
    struct EnemyData {
        uint64_t object{};
        Vector3  position{};
        int      health{};
        float    distance{};
        uint32_t net_id{};  // prevents stale nickname after object-address reuse
        long long sampled_at_ms{}; // last verified live position, not draw time
    };
    const std::vector<EnemyData>& enemies();   // current frame's enemy list
    const std::vector<EnemyData>& aim_candidates(); // all teams, separate from ESP
    struct TransformLayoutInfo {
        unsigned data{},index{},entries{},parents{};
        bool valid{};
    };
    bool native_transform_layout(uint64_t object,uint32_t id,TransformLayoutInfo& out);
    bool rig_bone(const EnemyData& actor, int bone_id, Vector3& out,
                  long long* pose_sample_ms = nullptr);
    bool  camera_valid();
    // True when the selected camera's view/projection matrices are read
    // directly from an address rather than reconstructed from transforms.
    // This does NOT independently establish the *rendered* camera identity.
    bool  camera_matrices_direct();
    struct CameraTelemetry {
        // 0 none, 1 freshly read matrix, 2 transform fallback, 3 stale/failed.
        int source = 0;
        uint64_t address = 0;
        uint64_t sample_id = 0;
        long long age_ms = -1;
    };
    CameraTelemetry camera_telemetry();
    const matrix& view_matrix();
    const matrix& proj_matrix();
    Vector3 local_position();
    uint64_t camera_address();
    uint64_t local_player_address();
    uint32_t local_network_id(); // refreshed on every respawn
    // True while dead or while local life state cannot be confirmed.
    // Does not change the ESP/Aim toggles saved in the UI.
    bool gameplay_paused();
    bool needs_live_render();
    bool local_player_dead();
    // Rendering remains active during death when the spectator camera is valid.
    bool spectator_esp_active();
}
