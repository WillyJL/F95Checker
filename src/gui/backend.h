#pragma once

#include "gui.h"

bool gui_backend_init(gui_t* gui);

void gui_backend_process_events(gui_t* gui);
void gui_backend_wait_idle_time(gui_t* gui);

void gui_backend_free(gui_t* gui);
