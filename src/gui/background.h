#pragma once

#include "gui.h"

// Starts a refresh, the background timer starts over once it's done like Python
bool gui_refresh(gui_t* gui, game_t* const* games, size_t count, app_refresh_flags_t flags);

// Python's check_notifs() on its own, the background timers start over like for a refresh
bool gui_notifs_check(gui_t* gui);

// Python's F95zone watched and bookmarks imports run like a refresh, without resetting the timers
bool gui_import_f95zone(gui_t* gui, bool bookmarks);

void gui_background_set_paused(gui_t* gui, bool paused);
// The next periodic refresh or notifications check, 0 if none is scheduled
timestamp_t gui_background_next(gui_t* gui);

// Schedules and runs the periodic refresh and notifications check while in background mode
void gui_background_tick(gui_t* gui, timestamp_t now);
