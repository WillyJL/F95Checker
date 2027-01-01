#pragma once

#include "gui.h"

// False with why in error
bool gui_window_init(gui_t* gui, m_string_ptr error);

// Whether the window can be seen and moved with its title bar at this position
bool gui_window_is_reachable(SDL_Rect window, const SDL_Rect* displays, size_t displays_count);

void gui_window_show(gui_t* gui);
void gui_window_hide(gui_t* gui);
void gui_window_set_vsync(gui_t* gui, bool vsync);
// Of the display the window is on, after it moved or the display mode changed
void gui_window_update_refresh_rate(gui_t* gui);
// Length of a frame at the refresh rate, as 60 Hz when it's unknown
uint64_t gui_window_frame_ns(float32_t refresh_rate);

void gui_window_process_event(gui_t* gui, SDL_Event* event);
// Keeps what to open with next time, flags are the window's after the event
void gui_window_track(gui_t* gui, const SDL_WindowEvent* event, SDL_WindowFlags flags);
// After drawing a frame, hides the mouse and frees it from the edges while a value is dragged
void gui_window_infinite_drag(gui_t* gui);
bool gui_window_should_draw(gui_t* gui);
void gui_window_new_frame(gui_t* gui);
// Returns the ns spent waiting for the swapchain, for VSync or the GPU
uint64_t gui_window_render(gui_t* gui);

void gui_window_free(gui_t* gui);
