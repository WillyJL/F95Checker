#pragma once

#include "gui.h"

// Starts a refresh, the background timer starts over once it's done like Python
bool gui_refresh(gui_t* gui, game_t* const* games, size_t count, app_refresh_flags_t flags);

void gui_background_set_paused(gui_t* gui, bool paused);

// Schedules and runs the periodic refresh while in background mode
void gui_background_tick(gui_t* gui, timestamp_t now);
