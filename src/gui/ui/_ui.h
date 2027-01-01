#pragma once

#include "../gui.h"

#include "components/_components.h" // IWYU pragma: export
#include "widgets/_widgets.h" // IWYU pragma: export

#define PFX "Gui"

float32_t gui_ui_size(gui_t* gui, float32_t size);
// Rounded, but only 100 once progress reaches total, so it doesn't say done while finishing
int32_t gui_ui_percent(int64_t progress, int64_t total);
ImColor4 gui_ui_color_alpha(gui_t* gui, ImColor4 color, float32_t alpha);
ImColor4 gui_ui_color_text(gui_t* gui, ImColor4 background_color);
bool gui_ui_is_topmost(gui_t* gui);
// Games of the current tab in the order they are shown, NULL before the first index rebuild
game_ptr_array_t* gui_ui_shown_games(gui_t* gui);
bool gui_ui_should_close_weak_modal(gui_t* gui);
// Escape closes the topmost context menu or other popup that isn't a modal, which Dear ImGui only
// does with keyboard navigation. That's off, it takes the arrow keys and cycles through buttons.
// Call before drawing anything else, Escape is then taken for the frame.
void gui_ui_escape_closes_popup(gui_t* gui);
// For typing while nothing else has the keyboard, call before the text field and only when no item
// is active. Handles backspace itself and focuses the field next, true if text changed.
bool gui_ui_capture_typing(gui_t* gui, m_string_ptr text);
