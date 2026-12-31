// Shared controls for the menu.
#pragma once
#include "../theme/theme.hpp"
#include <vector>
#include <functional>

namespace ui::widgets {

// Small dim heading above a block of options ("World", "grenades", ...).
// `bright` draws it in the section-title tone instead of the muted one.
void group(const char* name, float a, bool bright = false);

// Rows are laid out in `n` columns until columns(1) is called again.
// A row only advances the cursor once the last column of that row is filled.
void columns(int n);

// Large toggle with optional color swatches and display mode.
bool checkbox(const char* name, bool* v, float a,
              ImVec4* c1 = nullptr, ImVec4* c2 = nullptr, bool enabled = true,
              int* display_mode = nullptr, const char* const* mode_labels = nullptr);

// Full-width red slider with label and value above the track.
bool slider(const char* name, float* v, float mn, float mx, float a, const char* fmt = "%.1f");

bool combo(const char* name, int* v, const std::vector<const char*>& items, float a);

// Standalone colour row, for a colour that belongs to no checkbox.
void colorpick(const char* name, ImVec4* v, float a);

// Vertical breathing room. The reference draws no rule between rows.
void separator(float a);

bool button(const char* name, float a, std::function<void()> on_click = nullptr);

}
