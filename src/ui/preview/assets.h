// Runtime asset access for the preview stage.
//
// Assets are NOT compiled into the binary: a 3.7 MB model as a C array makes
// the on-device build crawl. compile.sh embeds them in the launcher .sh as
// payload blocks instead, and the launcher writes them next to the binary.
#pragma once
#include <imgui.h>
#include <cstddef>
#include <string>
#include <vector>

namespace preview::assets {

// Search order: $ALCHEAT_ASSETS, <dir of this
// executable>, <dir>/assets, /data/local/tmp/.ALcheat. Resolved once.
const std::string& dir();

// Whole file, empty when it cannot be read.
const std::vector<unsigned char>& file(const char* name);

// Decodes a PNG/JPG through stb_image and uploads it as a GLES texture.
// Returns 0 on failure. Width/height are optional outputs.
ImTextureID texture(const char* name, int* width = nullptr, int* height = nullptr);

// Idle release: free 3D-preview blobs and ordinary textures, while keeping
// the shared weapon-atlas GL texture alive for the in-game HUD.
// Load an avatar JPEG/PNG from the writable asset directory. Checks file freshness;
// does not cache a missing file forever. Must be called on the EGL render thread.
ImTextureID dynamic_avatar(const char* name, int* width = nullptr, int* height = nullptr);
void clear_dynamic_avatars();
// Actual PNG/JPEG payload decode (does not require a GL context).
bool can_decode_avatar_bytes(const std::vector<unsigned char>& data);

void release_preview_resources();

// Final release: delete all cached textures (including the weapon atlas).
// Call before the ImGui renderer/context is destroyed.
void shutdown();

} // namespace preview::assets
