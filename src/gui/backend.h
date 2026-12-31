#pragma once

#include "gui.h"

// False with why in error
bool gui_backend_init(gui_t* gui, m_string_ptr error);

// Sets how long SDL took to gather them from the system, and how many there were
void gui_backend_process_events(gui_t* gui, uint64_t* pump_ns, uint32_t* count);
void gui_backend_wait_idle_time(gui_t* gui);

void gui_backend_free(gui_t* gui);
