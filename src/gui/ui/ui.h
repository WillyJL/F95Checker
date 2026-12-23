#pragma once

#include "../gui.h"

void gui_ui_init(gui_t* gui);

void gui_ui_apply_styles(gui_t* gui);
void gui_ui_draw(gui_t* gui);
// Also while hidden, so results are notified about and games the browser extension adds are in
// the library right away like Python
void gui_ui_tick(gui_t* gui);
// A file or folder dropped on the window
void gui_ui_drop(gui_t* gui, const char* path);

void gui_ui_free(gui_t* gui);
