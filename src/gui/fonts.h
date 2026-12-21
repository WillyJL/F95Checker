#pragma once

#include "gui.h"

// Finds system fallback fonts, then loads all fonts
void gui_fonts_init(gui_t* gui);

// Loads all fonts with the fallbacks already in gui->fonts.fallbacks
void gui_fonts_load(gui_t* gui);

void gui_fonts_free(gui_t* gui);
