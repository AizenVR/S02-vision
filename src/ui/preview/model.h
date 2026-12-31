// Skinned character for the ESP preview, ported from nyxware-imgui (src/nyx_model.*).
// Texture path adapted to the ImGui 1.90 ImTextureID API (this project's ImGui).
// Loads the baked .nyxmdl format from memory, plays its lobby idle clips, skins on the CPU and emits
// depth-sorted textured triangles into an ImDrawList (works with any renderer backend).
#pragma once
#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <utility>
#include <vector>

namespace preview {

struct Blob {
    const unsigned char* data = nullptr;
    size_t               size = 0;
};

class SkinnedModel {
public:
    // `find_texture` resolves the texture file names stored in the model (e.g. "ct_diffuse.png").
    bool load(Blob model, Blob (*find_texture)(const char* name));
    void unload();   // call before ImGui::DestroyContext()
    bool loaded() const { return !verts_.empty(); }
    float height() const { return bounds_max_[1] - bounds_min_[1]; }

    // Lobby clip player: idles play back to back, the next one picked at random by weight.
    void restart(unsigned int seed = 0x9E3779B9u);
    void advance(float dt);

    // Perspective camera orbiting the model: the model turns by `yaw`, the camera looks down by `pitch`.
    struct Camera {
        ImRect viewport;
        float  yaw = 0.0f;
        float  pitch = 0.10f;   // radians
        float  fov_y = 0.40f;   // radians
        float  fill = 0.74f;    // model height as a fraction of the viewport height
        float  floor = 0.86f;   // feet line as a fraction of the viewport height
        float  offset_x = 0.0f; // horizontal shift of the model origin (screen px)
    };

    // Evaluate the current frame through `cam`. Call before draw()/project()/joints/bounds.
    void   pose(const Camera& cam);
    void   draw(ImDrawList* dl, float alpha = 1.0f) const;
    // Body bounds in the first animation frame (stable while the idle plays; used to fit the camera).
    ImRect rest_bounds(const Camera& cam, bool with_weapon = false);
    // Model space (metres, y up, feet at y = 0) to screen, with the camera of the last pose().
    ImVec2 project(float x, float y, float z, float* depth = nullptr) const;

    ImRect screen_bounds() const { return bounds_; } // body only, weapon excluded
    int    find_joint(const char* name) const;
    // CPU-skinned geometry for the real chams preview (valid after pose()):
    // object-space positions/normals and the index buffer.
    const float* skinned_positions() const { return skinned_pos_.data(); }
    const float* skinned_normals() const { return skinned_nrm_.data(); }
    int          skinned_vertices() const { return (int)verts_.size(); }
    const unsigned int* skinned_indices() const { return indices_.data(); }
    int          skinned_indices_count() const { return (int)indices_.size(); }
    void         pivot(float& x, float& z) const { x = pivot_[0]; z = pivot_[1]; }
    ImVec2 joint_screen(int i) const { return joint_screen_[i]; }
    void   joint_world(int i, float out[3]) const { out[0] = joint_world_[i * 3]; out[1] = joint_world_[i * 3 + 1]; out[2] = joint_world_[i * 3 + 2]; }

private:
    struct Vertex { float pos[3], nrm[3], uv[2]; unsigned char bone[4]; float weight[4]; };
    struct Joint { int parent; float bind[3]; std::string name; };
    struct Submesh { unsigned int start, count, flags; };
    struct Clip { std::string name; int first, count, weight, flags; float duration(float dt) const { return (count - 1) * dt; } };

    std::vector<Vertex>        verts_;
    std::vector<unsigned int>  indices_;
    std::vector<Submesh>       submeshes_;
    std::vector<unsigned char> body_vertex_;  // 1 = belongs to a body submesh (bounds)
    std::vector<float>         rest_;         // vertex positions in the first frame
    std::vector<float>         frames_;       // frame_count * bone_count * 12
    std::vector<Joint>         joints_;
    std::vector<Clip>          clips_;
    unsigned int               gl_texture_ = 0;   // GLES texture name, 0 when absent
    ImTextureID                texture_ = 0;      // same texture as an ImGui id
    int   bone_count_ = 0, frame_count_ = 0;
    int   clip_ = 0;
    float clip_time_ = 0.0f;
    unsigned int rng_ = 0x9E3779B9u;
    float frame_dt_ = 1.0f / 30.0f;
    float bounds_min_[3] = {}, bounds_max_[3] = {};
    float pivot_[2] = { 0, 0 };               // rotation pivot (x, z): hips at frame 0

    int  pick_next();
    void set_camera(const Camera& cam);
    bool load_texture_atlas(const std::vector<std::string>& names, Blob (*find_texture)(const char*));

    float  cy_ = 1.0f, sy_ = 0.0f, cp_ = 1.0f, sp_ = 0.0f, dist_ = 1.0f, focal_ = 1.0f, look_y_ = 0.0f;
    ImVec2 centre_;

    std::vector<ImVec2> screen_;
    std::vector<float>  depth_;
    std::vector<ImU32>  color_;
    std::vector<float>  skinned_pos_;
    std::vector<float>  skinned_nrm_;
    std::vector<ImVec2> joint_screen_;
    std::vector<float>  joint_world_;
    std::vector<float>  skin_;                // per-pose bone matrices
    std::vector<std::pair<float, int>> order_; // (depth, first index of the triangle)
    ImRect bounds_;
};

} // namespace preview
