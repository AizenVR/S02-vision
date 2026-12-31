// Port of nyxware-imgui's SkinnedModel (src/nyx_model.cpp); file I/O replaced by in-memory blobs.
#include "model.h"
#include <GLES3/gl3.h>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <cstring>

// STB_IMAGE_IMPLEMENTATION lives in assets.cpp; a second copy here would be a
// duplicate-symbol link error.
#include <stb/stb_image.h>

namespace preview {

template <typename T> static T read(const unsigned char* p) {
    T v;
    memcpy(&v, p, sizeof(T));
    return v;
}

bool SkinnedModel::load(Blob blob, Blob (*find_texture)(const char*)) {
    const unsigned char* b = blob.data;
    if (!b || blob.size < 56 || memcmp(b, "NYXM", 4) != 0)
        return false;
    const unsigned int version = read<unsigned int>(b + 4), nv = read<unsigned int>(b + 8), ni = read<unsigned int>(b + 12);
    const unsigned int nb = read<unsigned int>(b + 16), nf = read<unsigned int>(b + 20);
    frame_dt_ = read<float>(b + 24);
    memcpy(bounds_min_, b + 28, 12);
    memcpy(bounds_max_, b + 40, 12);
    const unsigned int nsub = read<unsigned int>(b + 52);
    if (version != 3 || nsub == 0 || nsub > 16)
        return false;

    size_t o = 56;
    std::vector<std::string> tex_names;
    for (unsigned int s = 0; s < nsub; s++, o += 64) {
        submeshes_.push_back({ read<unsigned int>(b + o), read<unsigned int>(b + o + 4), read<unsigned int>(b + o + 8) });
        char name[53] = {};
        memcpy(name, b + o + 12, 52);
        tex_names.push_back(name);
    }
    const size_t need = o + (size_t)nv * 52 + (size_t)ni * 4 + (size_t)nf * nb * 48 + (size_t)nb * 48 + 4;
    if (blob.size < need)
        return false;

    verts_.resize(nv);
    for (unsigned int i = 0; i < nv; i++, o += 52) {
        Vertex& v = verts_[i];
        memcpy(v.pos, b + o, 32); // pos, normal, uv
        memcpy(v.bone, b + o + 32, 4);
        memcpy(v.weight, b + o + 36, 16);
    }
    indices_.resize(ni);
    memcpy(indices_.data(), b + o, (size_t)ni * 4);
    o += (size_t)ni * 4;
    frames_.resize((size_t)nf * nb * 12);
    memcpy(frames_.data(), b + o, frames_.size() * 4);
    o += frames_.size() * 4;
    joints_.resize(nb);
    for (unsigned int i = 0; i < nb; i++, o += 48) {
        joints_[i].parent = read<int>(b + o);
        memcpy(joints_[i].bind, b + o + 4, 12);
        char name[33] = {};
        memcpy(name, b + o + 16, 32);
        joints_[i].name = name;
    }
    bone_count_ = (int)nb;
    frame_count_ = (int)nf;
    const unsigned int nclips = read<unsigned int>(b + o);
    o += 4;
    for (unsigned int c = 0; c < nclips && o + 48 <= blob.size; c++, o += 48) {
        char name[33] = {};
        memcpy(name, b + o, 32);
        unsigned int v[4];
        memcpy(v, b + o + 32, 16);
        if (v[1] >= 2 && v[0] + v[1] <= nf)
            clips_.push_back({ name, (int)v[0], (int)v[1], (int)v[2], (int)v[3] });
    }
    if (clips_.empty() || !load_texture_atlas(tex_names, find_texture)) {
        verts_.clear();
        return false;
    }
    restart();

    // Pose of the first frame (camera fitting).
    rest_.clear();
    rest_.reserve((size_t)nv * 3);
    for (const Vertex& v : verts_) {
        float p[3] = { 0, 0, 0 };
        for (int k = 0; k < 4; k++) {
            if (v.weight[k] <= 0.0f) continue;
            const float* M = &frames_[((size_t)clips_[0].first * bone_count_ + v.bone[k]) * 12];
            for (int r = 0; r < 3; r++)
                p[r] += v.weight[k] * (M[r * 4 + 0] * v.pos[0] + M[r * 4 + 1] * v.pos[1] + M[r * 4 + 2] * v.pos[2] + M[r * 4 + 3]);
        }
        rest_.insert(rest_.end(), p, p + 3);
    }

    // Rotate around the hips rather than the bounds centre (arms and weapon reach far forward).
    const int hips = find_joint("Hips");
    if (hips >= 0) {
        const float* M = &frames_[((size_t)clips_[0].first * bone_count_ + hips) * 12];
        const float* q = joints_[hips].bind;
        pivot_[0] = M[0] * q[0] + M[1] * q[1] + M[2] * q[2] + M[3];
        pivot_[1] = M[8] * q[0] + M[9] * q[1] + M[10] * q[2] + M[11];
    }
    return true;
}

// Textures are packed side by side into one atlas (single depth-sorted draw), UVs remapped per submesh.
bool SkinnedModel::load_texture_atlas(const std::vector<std::string>& names, Blob (*find_texture)(const char*)) {
    struct Img { int w = 4, h = 4, x = 0; unsigned char* px = nullptr; };
    std::vector<Img> imgs(names.size());
    const int pad = 4;
    int aw = 0, ah = 0;
    for (size_t s = 0; s < names.size(); s++) {
        const Blob t = find_texture ? find_texture(names[s].c_str()) : Blob{};
        int n = 0;
        if (t.data)
            imgs[s].px = stbi_load_from_memory(t.data, (int)t.size, &imgs[s].w, &imgs[s].h, &n, 4);
        if (!imgs[s].px) imgs[s].w = imgs[s].h = 4;
        imgs[s].x = aw;
        aw += imgs[s].w + pad;
        ah = ImMax(ah, imgs[s].h);
    }
    aw -= pad;

    // ImGui 1.90 has no ImTextureData: build the atlas here and upload it as a
    // plain GLES texture, then hand ImGui the texture name as an ImTextureID.
    std::vector<unsigned char> atlas((size_t)aw * ah * 4, 0);
    for (size_t s = 0; s < imgs.size(); s++) {
        for (int y = 0; y < imgs[s].h; y++)
            for (int x = 0; x < imgs[s].w; x++) {
                unsigned char* d = atlas.data() + ((size_t)y * aw + imgs[s].x + x) * 4;
                if (imgs[s].px) memcpy(d, imgs[s].px + ((size_t)y * imgs[s].w + x) * 4, 4);
                else            d[0] = d[1] = d[2] = 255;
                d[3] = 255;
            }
        if (imgs[s].px) stbi_image_free(imgs[s].px);
    }

    GLint prev = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glGenTextures(1, &gl_texture_);
    if (!gl_texture_) return false;
    glBindTexture(GL_TEXTURE_2D, gl_texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, aw, ah, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.data());
    glBindTexture(GL_TEXTURE_2D, (GLuint)prev);
    texture_ = (ImTextureID)(intptr_t)gl_texture_;

    std::vector<unsigned char> done(verts_.size(), 0);
    body_vertex_.assign(verts_.size(), 0);
    for (size_t s = 0; s < submeshes_.size(); s++)
        for (unsigned int k = submeshes_[s].start; k < submeshes_[s].start + submeshes_[s].count && k < indices_.size(); k++) {
            const unsigned int vi = indices_[k];
            if (done[vi]) continue;
            done[vi] = 1;
            body_vertex_[vi] = (submeshes_[s].flags & 1) ? 1 : 0;
            Vertex& v = verts_[vi];
            const float u = ImClamp(v.uv[0], 0.0f, 1.0f), t = ImClamp(1.0f - v.uv[1], 0.0f, 1.0f); // texture space, y down
            v.uv[0] = (imgs[s].x + u * imgs[s].w) / aw;
            v.uv[1] = (t * imgs[s].h) / ah;
        }
    return true;
}

void SkinnedModel::unload() {
    if (gl_texture_) {
        glDeleteTextures(1, &gl_texture_);
        gl_texture_ = 0;
    }
    texture_ = 0;
    // Do not retain animation data and skinned vertices for the entire match
    // after the preview disappears: some low-RAM devices reclaim the game first.
    verts_.clear(); verts_.shrink_to_fit();
    indices_.clear(); indices_.shrink_to_fit();
    submeshes_.clear(); submeshes_.shrink_to_fit();
    body_vertex_.clear(); body_vertex_.shrink_to_fit();
    rest_.clear(); rest_.shrink_to_fit();
    frames_.clear(); frames_.shrink_to_fit();
    joints_.clear(); joints_.shrink_to_fit();
    clips_.clear(); clips_.shrink_to_fit();
    screen_.clear(); screen_.shrink_to_fit();
    depth_.clear(); depth_.shrink_to_fit();
    color_.clear(); color_.shrink_to_fit();
    skinned_pos_.clear(); skinned_pos_.shrink_to_fit();
    skinned_nrm_.clear(); skinned_nrm_.shrink_to_fit();
    joint_screen_.clear(); joint_screen_.shrink_to_fit();
    joint_world_.clear(); joint_world_.shrink_to_fit();
    skin_.clear(); skin_.shrink_to_fit();
    order_.clear(); order_.shrink_to_fit();
    bone_count_ = frame_count_ = 0;
}

int SkinnedModel::find_joint(const char* name) const {
    for (int i = 0; i < (int)joints_.size(); i++)
        if (joints_[i].name == name) return i;
    return -1;
}

ImVec2 SkinnedModel::project(float px, float py, float pz, float* depth) const {
    px -= pivot_[0];
    pz -= pivot_[1];
    const float x = px * cy_ + pz * sy_, z = -px * sy_ + pz * cy_, y = py - look_y_;
    const float vy = y * cp_ + z * sp_;
    const float vz = -y * sp_ + z * cp_ + dist_;
    if (depth) *depth = vz;
    return ImVec2(centre_.x + focal_ * x / vz, centre_.y - focal_ * vy / vz);
}

void SkinnedModel::set_camera(const Camera& cam) {
    const float yaw = IM_PI + cam.yaw; // the model faces the camera, turned by yaw
    cy_ = std::cos(yaw); sy_ = std::sin(yaw);
    cp_ = std::cos(cam.pitch); sp_ = std::sin(cam.pitch);
    const float h = height();
    const float tan_half = std::tan(cam.fov_y * 0.5f);
    dist_ = h / cam.fill / (2.0f * tan_half);
    focal_ = cam.viewport.GetHeight() / (2.0f * tan_half);
    look_y_ = h * 0.5f;
    // feet (model origin) on the floor line
    const float o_vy = -look_y_ * cp_, o_vz = look_y_ * sp_ + dist_;
    centre_ = ImVec2(cam.viewport.GetCenter().x + cam.offset_x, cam.viewport.Min.y + cam.viewport.GetHeight() * cam.floor + focal_ * o_vy / o_vz);
}

ImRect SkinnedModel::rest_bounds(const Camera& cam, bool with_weapon) {
    if (!loaded()) return ImRect();
    set_camera(cam);
    ImRect r(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (size_t i = 0; i < verts_.size(); i++)
        if (with_weapon || body_vertex_[i])
            r.Add(project(rest_[i * 3], rest_[i * 3 + 1], rest_[i * 3 + 2]));
    return r;
}

void SkinnedModel::restart(unsigned int seed) {
    rng_ = seed ? seed : 1u;
    clip_ = 0;
    clip_time_ = 0.0f;
}

int SkinnedModel::pick_next() {
    int total = 0;
    for (const Clip& c : clips_) total += (c.flags & 1) ? ImMax(c.weight, 0) : 0;
    if (total <= 0) return clip_;
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; // xorshift32
    int r = (int)(rng_ % (unsigned int)total);
    for (int i = 0; i < (int)clips_.size(); i++)
        if (clips_[i].flags & 1) {
            r -= ImMax(clips_[i].weight, 0);
            if (r < 0) return i;
        }
    return clip_;
}

void SkinnedModel::advance(float dt) {
    if (clips_.empty()) return;
    clip_time_ += ImMax(dt, 0.0f);
    for (int guard = 0; guard < 16 && clip_time_ >= clips_[clip_].duration(frame_dt_); guard++) {
        clip_time_ -= clips_[clip_].duration(frame_dt_);
        clip_ = pick_next();
    }
}

void SkinnedModel::pose(const Camera& cam) {
    if (!loaded()) return;
    // Frame interpolation within the current clip.
    const Clip& clip = clips_[clip_];
    const float ft = ImClamp(clip_time_ / frame_dt_, 0.0f, (float)(clip.count - 1));
    const int f0 = ImMin((int)ft, clip.count - 1), f1 = ImMin(f0 + 1, clip.count - 1);
    const float w = ft - (float)f0;
    skin_.resize((size_t)bone_count_ * 12);
    const float* a = &frames_[(size_t)(clip.first + f0) * bone_count_ * 12];
    const float* b = &frames_[(size_t)(clip.first + f1) * bone_count_ * 12];
    for (size_t i = 0; i < skin_.size(); i++) skin_[i] = a[i] + (b[i] - a[i]) * w;

    set_camera(cam);
    const size_t nv = verts_.size();
    screen_.resize(nv);
    depth_.resize(nv);
    color_.resize(nv);
    skinned_pos_.resize(nv * 3);
    skinned_nrm_.resize(nv * 3);
    // Key light from the front-left-top plus a rim (view space: camera looks along +z).
    const float L[3] = { -0.42f, 0.62f, -0.66f };
    float bmin[2] = { 1e9f, 1e9f }, bmax[2] = { -1e9f, -1e9f };
    for (size_t i = 0; i < nv; i++) {
        const Vertex& v = verts_[i];
        float p[3] = { 0, 0, 0 }, n[3] = { 0, 0, 0 };
        for (int k = 0; k < 4; k++) {
            const float wk = v.weight[k];
            if (wk <= 0.0f) continue;
            const float* M = &skin_[(size_t)v.bone[k] * 12];
            for (int r = 0; r < 3; r++) {
                p[r] += wk * (M[r * 4 + 0] * v.pos[0] + M[r * 4 + 1] * v.pos[1] + M[r * 4 + 2] * v.pos[2] + M[r * 4 + 3]);
                n[r] += wk * (M[r * 4 + 0] * v.nrm[0] + M[r * 4 + 1] * v.nrm[1] + M[r * 4 + 2] * v.nrm[2]);
            }
        }
        screen_[i] = project(p[0], p[1], p[2], &depth_[i]);
        skinned_pos_[i * 3] = p[0];
        skinned_pos_[i * 3 + 1] = p[1];
        skinned_pos_[i * 3 + 2] = p[2];
        skinned_nrm_[i * 3] = n[0];
        skinned_nrm_[i * 3 + 1] = n[1];
        skinned_nrm_[i * 3 + 2] = n[2];
        if (body_vertex_[i]) {
            bmin[0] = ImMin(bmin[0], screen_[i].x); bmax[0] = ImMax(bmax[0], screen_[i].x);
            bmin[1] = ImMin(bmin[1], screen_[i].y); bmax[1] = ImMax(bmax[1], screen_[i].y);
        }
        const float nx = n[0] * cy_ + n[2] * sy_, nz0 = -n[0] * sy_ + n[2] * cy_;
        const float ny = n[1] * cp_ + nz0 * sp_, nz = -n[1] * sp_ + nz0 * cp_;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz) + 1e-6f;
        const float d = ImMax(0.0f, (nx * L[0] + ny * L[1] + nz * L[2]) / len);
        const float rim = std::pow(1.0f - ImMin(1.0f, std::fabs(nz / len)), 3.0f) * 0.30f;
        const int g = (int)(ImMin(1.0f, 0.46f + 0.62f * d + rim) * 255.0f + 0.5f);
        color_[i] = IM_COL32(g, g, g, 255);
    }
    bounds_ = ImRect(bmin[0], bmin[1], bmax[0], bmax[1]);

    // Joints: world = skin * bind joint.
    joint_screen_.resize(joints_.size());
    joint_world_.resize(joints_.size() * 3);
    for (size_t j = 0; j < joints_.size(); j++) {
        const float* M = &skin_[j * 12];
        const float* q = joints_[j].bind;
        float* p = &joint_world_[j * 3];
        for (int r = 0; r < 3; r++)
            p[r] = M[r * 4 + 0] * q[0] + M[r * 4 + 1] * q[1] + M[r * 4 + 2] * q[2] + M[r * 4 + 3];
        joint_screen_[j] = project(p[0], p[1], p[2]);
    }

    // Back-face culling + painter's sort (far to near).
    order_.clear();
    for (size_t t = 0; t + 2 < indices_.size(); t += 3) {
        const ImVec2 &p0 = screen_[indices_[t]], &p1 = screen_[indices_[t + 1]], &p2 = screen_[indices_[t + 2]];
        if ((p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x) <= 0.0f) continue;
        order_.push_back({ depth_[indices_[t]] + depth_[indices_[t + 1]] + depth_[indices_[t + 2]], (int)t });
    }
    std::sort(order_.begin(), order_.end(), [](const std::pair<float, int>& x, const std::pair<float, int>& y) { return x.first > y.first; });
}

void SkinnedModel::draw(ImDrawList* dl, float alpha) const {
    if (!loaded() || order_.empty() || alpha <= 0.0f || !texture_) return;
    dl->PushTextureID(texture_);
    const int nv = (int)verts_.size();
    dl->PrimReserve((int)order_.size() * 3, nv);
    const unsigned int base = dl->_VtxCurrentIdx;
    const ImU32 a = (ImU32)(ImClamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    for (int i = 0; i < nv; i++) {
        ImDrawVert& v = dl->_VtxWritePtr[i];
        v.pos = screen_[i];
        v.uv = ImVec2(verts_[i].uv[0], verts_[i].uv[1]);
        v.col = (color_[i] & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    }
    ImDrawIdx* iw = dl->_IdxWritePtr;
    for (const auto& o : order_) {
        *iw++ = (ImDrawIdx)(base + indices_[o.second]);
        *iw++ = (ImDrawIdx)(base + indices_[o.second + 1]);
        *iw++ = (ImDrawIdx)(base + indices_[o.second + 2]);
    }
    dl->_VtxWritePtr += nv;
    dl->_IdxWritePtr = iw;
    dl->_VtxCurrentIdx += nv;
    dl->PopTextureID();
}

} // namespace preview
