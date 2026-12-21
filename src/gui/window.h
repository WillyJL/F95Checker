#pragma once

#include "gui.h"

bool gui_window_init(gui_t* gui);

// Whether the window can be seen and moved with its title bar at this position
bool gui_window_is_reachable(SDL_Rect window, const SDL_Rect* displays, size_t displays_count);

void gui_window_show(gui_t* gui);
void gui_window_hide(gui_t* gui);
void gui_window_set_vsync(gui_t* gui, bool vsync);

void gui_window_process_event(gui_t* gui, SDL_Event* event);
bool gui_window_should_draw(gui_t* gui);
void gui_window_new_frame(gui_t* gui);
void gui_window_render(gui_t* gui);

void gui_window_free(gui_t* gui);
