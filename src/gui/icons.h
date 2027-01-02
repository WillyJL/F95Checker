#pragma once

#include "gui.h"

extern const uint8_t gui_icons_icon_png[];
extern const size_t gui_icons_icon_png_size;

void gui_icons_init(gui_t* gui);

void gui_icons_free(gui_t* gui);
