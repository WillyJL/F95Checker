#pragma once

#include "gui.h"

#define GUI_INI_FILE_NAME "imgui.ini"

// Text is empty if there is no usable file
void gui_ini_read(gui_t* gui, m_string_t ini);
void gui_ini_save(gui_t* gui);

// For values like "Size=1280,720" of the main window
bool gui_ini_get_point(const m_string_t ini, const char* key, SDL_Point* point);
bool gui_ini_get_int(const m_string_t ini, const char* key, int32_t* number);
// Replaces it if it's already there
void gui_ini_add_point(m_string_t ini, const char* key, SDL_Point point);
void gui_ini_add_int(m_string_t ini, const char* key, int32_t number);

// Id that the Python version's older Dear ImGui gives to an item named name in its main frame
ImGuiID gui_ini_python_main_frame_id(const char* name);
