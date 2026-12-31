#include "assets.h"

#include <GLES3/gl3.h>
#include <cstdint>
#include <climits>
#include <EGL/egl.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "../../game/avatar_feed.hpp"
#include <chrono>
#include <unistd.h>
#include <sys/stat.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb/stb_image.h>

namespace preview::assets {
namespace {

std::map<std::string, std::vector<unsigned char>> g_files;
struct Tex { unsigned int id = 0; int w = 0, h = 0; };
std::map<std::string, Tex> g_textures;

bool readable(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string exe_dir() {
    char buf[4096];
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return {};
    buf[n] = '\0';
    char* slash = std::strrchr(buf, '/');
    if (!slash) return {};
    *slash = '\0';
    return buf;
}

// A directory counts as the asset directory only if the model is actually in
// it. Picking a directory that merely exists would hide the real problem.
bool holds_assets(const std::string& d) {
    return !d.empty() && readable(d + "/ct.nyxmdl");
}

std::string resolve() {
    if (const char* env = std::getenv("ALCHEAT_ASSETS")) {
        if (holds_assets(env)) return env;
    }
    const std::string exe = exe_dir();
    for (const std::string& candidate : {
             exe,
             exe.empty() ? std::string() : exe + "/assets",
             std::string("/data/local/tmp/.VISION"),
             std::string("/data/local/tmp/VISION/assets"),
         }) {
        if (holds_assets(candidate)) return candidate;
    }
    return {};
}

} // namespace

const std::string& dir() {
    static const std::string d = resolve();
    return d;
}

const std::vector<unsigned char>& file(const char* name) {
    static const std::vector<unsigned char> empty;
    if (!name || !*name) return empty;

    auto it = g_files.find(name);
    if (it != g_files.end()) return it->second;

    std::vector<unsigned char>& out = g_files[name];
    if (dir().empty()) return out;

    const std::string path = dir() + "/" + name;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    // The largest shipped model is under 4 MiB. Reject damaged/replaced
    // files before allocating an unbounded vector on the render thread.
    constexpr long kMaxPreviewAssetBytes = 16L * 1024L * 1024L;
    if (size > 0 && size <= kMaxPreviewAssetBytes) {
        out.resize((size_t)size);
        if (std::fread(out.data(), 1, out.size(), f) != out.size()) out.clear();
    }
    std::fclose(f);
    return out;
}

ImTextureID texture(const char* name, int* width, int* height) {
    if (!name || !*name) return (ImTextureID)0;

    auto cached = g_textures.find(name);
    if (cached != g_textures.end()) {
        // Dimensions must come back on a cache hit too, or every frame after
        // the first sees 0x0 and the caller falls back.
        if (width) *width = cached->second.w;
        if (height) *height = cached->second.h;
        return (ImTextureID)(intptr_t)cached->second.id;
    }

    // GLES commands are only legal on the thread owning a live context.
    if (eglGetCurrentContext() == EGL_NO_CONTEXT) return (ImTextureID)0;
    const std::vector<unsigned char>& blob = file(name);
    if (blob.empty() || blob.size() > static_cast<size_t>(INT_MAX)) return (ImTextureID)0;

    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(blob.data(), (int)blob.size(), &w, &h, &channels, 4);
    GLint max_dimension = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_dimension);
    if (!pixels || w <= 0 || h <= 0 || max_dimension <= 0 ||
        w > max_dimension || h > max_dimension ||
        static_cast<uint64_t>(w) * static_cast<uint64_t>(h) > 4096ull * 4096ull) {
        if (pixels) stbi_image_free(pixels);
        return (ImTextureID)0;
    }

    GLint prev = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    GLuint id = 0;
    glGenTextures(1, &id);
    if (!id) {
        stbi_image_free(pixels);
        return (ImTextureID)0;
    }
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    // Consume an earlier GL error so a failed upload can be attributed.
    (void)glGetError();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    const GLenum upload_error = glGetError();
    glBindTexture(GL_TEXTURE_2D, (GLuint)prev);
    stbi_image_free(pixels);
    if (upload_error != GL_NO_ERROR) {
        glDeleteTextures(1, &id);
        return (ImTextureID)0;
    }

    g_textures[name] = Tex{ id, w, h };
    if (std::strcmp(name, "weapon_atlas.png") == 0) g_files.erase(name);
    if (width) *width = w;
    if (height) *height = h;
    return (ImTextureID)(intptr_t)id;
}

// Photo textures are separate from static assets. The source file can change
// while the game is running, and an absent file must not poison a future load.
namespace {
struct LivePhoto { Tex tex{}; long long size = -1; time_t modified = -1; long long last_stat = -1; };
std::map<std::string, LivePhoto> g_live_photos;
long long steady_millis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
}
ImTextureID dynamic_avatar(const char* name, int* width, int* height) {
    if (width) *width = 0;
    if (height) *height = 0;
    if (!name || !avatar_feed::safe_filename(name) || dir().empty()) return nullptr;
    if (eglGetCurrentContext() == EGL_NO_CONTEXT) return nullptr;
    const std::string filename(name);
    auto& live = g_live_photos[filename];
    const long long now = steady_millis();
    if (live.last_stat >= 0 && now >= live.last_stat && now - live.last_stat < 1250) {
        if (width) *width = live.tex.w;
        if (height) *height = live.tex.h;
        return (ImTextureID)(intptr_t)live.tex.id;
    }
    live.last_stat = now;
    struct stat st{};
    const std::string path = dir() + "/" + filename;
    if (lstat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || st.st_size > 2 * 1024 * 1024) {
        if (live.tex.id) glDeleteTextures(1, &live.tex.id);
        live.tex = {};
        live.size = -1;
        live.modified = -1;
        return nullptr;
    }
    if (live.tex.id && live.size == st.st_size && live.modified == st.st_mtime) {
        if (width) *width = live.tex.w;
        if (height) *height = live.tex.h;
        return (ImTextureID)(intptr_t)live.tex.id;
    }
    // A bounded read, never a network operation on the rendering thread.
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    std::vector<unsigned char> data((size_t)st.st_size);
    bool ok = std::fread(data.data(), 1, data.size(), f) == data.size();
    std::fclose(f);
    if (!ok) return nullptr;
    int w = 0, h = 0, c = 0;
    unsigned char* pixels = stbi_load_from_memory(data.data(), (int)data.size(), &w, &h, &c, 4);
    // Avatars are small, square profile photos, not arbitrary high-res images.
    if (!pixels || w <= 0 || h <= 0 || w > 1024 || h > 1024 ||
        (uint64_t)w * (uint64_t)h > 1024ull * 1024ull) {
        if (pixels) stbi_image_free(pixels);
        return nullptr;
    }
    GLuint id = 0;
    GLint prev = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glGenTextures(1, &id);
    if (!id) { stbi_image_free(pixels); return nullptr; }
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    (void)glGetError();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    const GLenum err = glGetError();
    glBindTexture(GL_TEXTURE_2D, (GLuint)prev);
    stbi_image_free(pixels);
    if (err != GL_NO_ERROR) { glDeleteTextures(1, &id); return nullptr; }
    if (live.tex.id) glDeleteTextures(1, &live.tex.id);
    live.tex = {id, w, h};
    live.size = st.st_size;
    live.modified = st.st_mtime;
    if (width) *width = w;
    if (height) *height = h;
    return (ImTextureID)(intptr_t)id;
}

bool can_decode_avatar_bytes(const std::vector<unsigned char>& data) {
    if (data.size() < 16 || data.size() > 1024 * 1024) return false;
    int w = 0, h = 0, c = 0;
    unsigned char* pixels = stbi_load_from_memory(data.data(), (int)data.size(), &w, &h, &c, 4);
    const bool ok = pixels && w > 0 && h > 0 && w <= 1024 && h <= 1024;
    if (pixels) stbi_image_free(pixels);
    return ok;
}

void clear_dynamic_avatars() {
    for (auto& photo : g_live_photos)
        if (photo.second.tex.id) glDeleteTextures(1, &photo.second.tex.id);
    g_live_photos.clear();
}

void release_preview_resources() {
    // Only the weapon atlas belongs to the static HUD texture cache. Avatar
    // photos are managed separately and remain alive during preview cleanup.
    for (auto it = g_textures.begin(); it != g_textures.end();) {
        if (it->first == "weapon_atlas.png") {
            ++it;
        } else {
            if (it->second.id) glDeleteTextures(1, &it->second.id);
            it = g_textures.erase(it);
        }
    }
    // Uploaded textures don't depend on their compressed source blobs.
    // Reload these files from disk if the menu is reopened.
    g_files.clear();
}

void shutdown() {
    clear_dynamic_avatars();
    for (auto& entry : g_textures)
        if (entry.second.id) glDeleteTextures(1, &entry.second.id);
    g_textures.clear();
    g_files.clear();
}

} // namespace preview::assets
