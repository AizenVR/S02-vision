// Preview stage: the animated player model with this project's ESP settings
// applied live. Visual only - it never touches game memory.
#pragma once
#include <imgui.h>

namespace preview {

void init();      // after ImGui::CreateContext()
void shutdown();     // final release of every texture, including shared textures
void release_idle(); // preview-only release; weapon ESP textures stay alive
void reset();     // restart the idle animation and the camera

// True once the model is in memory. False means the asset was not found; the
// card then says so instead of drawing an empty box.
bool ready();
const char* status();

// Draws the stage card at `pos` with `size`, including its frame.
// Drag inside it to turn the model.
void draw_card(ImVec2 pos, ImVec2 size, float alpha, bool edit_mode = false);

} // namespace preview
