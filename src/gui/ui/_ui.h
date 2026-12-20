#pragma once

#include "../gui.h"

#include "components/_components.h" // IWYU pragma: export
#include "widgets/_widgets.h" // IWYU pragma: export

#define PFX "Gui"

float32_t gui_ui_size(gui_t* gui, float32_t size);
ImColor4 gui_ui_color_alpha(gui_t* gui, ImColor4 color, float32_t alpha);
ImColor4 gui_ui_color_text(gui_t* gui, ImColor4 background_color);
bool gui_ui_is_topmost(gui_t* gui);
bool gui_ui_should_close_weak_modal(gui_t* gui);
