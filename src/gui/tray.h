#pragma once

#include "gui.h"

// False if the system has no tray, which leaves tray NULL and the window always shown
bool gui_tray_init(gui_t* gui);

void gui_tray_update(gui_t* gui);

void gui_tray_free(gui_t* gui);
