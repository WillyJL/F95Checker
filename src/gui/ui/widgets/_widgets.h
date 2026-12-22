#pragma once

#include "../../gui.h"

bool gui_ui_checkbox(gui_t* gui, const char* label, bool* value);
// Colored like a tag, with optional hover and click
void gui_ui_framed_text_begin(gui_t* gui, ImColor4 color, bool interaction);
void gui_ui_framed_text_end(gui_t* gui, bool interaction);
void gui_ui_datestamp(gui_t* gui, datestamp_t datestamp, const char* alt);
void gui_ui_game_added_on(gui_t* gui, game_t* game);
void gui_ui_game_copy_url_button(gui_t* gui, game_t* game);
void gui_ui_game_developer(gui_t* gui, game_t* game);
// Adds the timeline event and saves, if it changed
void gui_ui_game_set_finished(gui_t* gui, game_t* game, bool finished);
void gui_ui_game_finished_checkbox(gui_t* gui, game_t* game, const char* label);
// Adds the timeline event and saves, if it changed
void gui_ui_game_set_installed(gui_t* gui, game_t* game, bool installed);
void gui_ui_game_installed_checkbox(gui_t* gui, game_t* game, const char* label);
void gui_ui_game_last_launched(gui_t* gui, game_t* game);
void gui_ui_game_last_updated(gui_t* gui, game_t* game);
void gui_ui_game_launch_button(gui_t* gui, game_t* game);
void gui_ui_game_name(gui_t* gui, game_t* game);
void gui_ui_game_notes(gui_t* gui, game_t* game);
void gui_ui_game_open_folder_button(gui_t* gui, game_t* game);
void gui_ui_game_open_url_button(gui_t* gui, game_t* game);
void gui_ui_game_playtime(gui_t* gui, game_t* game);
void gui_ui_game_rating(gui_t* gui, game_t* game);
void gui_ui_game_remove_button(gui_t* gui, game_t* game);
void gui_ui_game_status(gui_t* gui, game_t* game);
void gui_ui_game_score(gui_t* gui, game_t* game);
void gui_ui_game_type(gui_t* gui, game_t* game);
// Shows hover_text in a tooltip when the last item or this text is hovered. Text can be NULL to use
// the last item, force shows it regardless.
void gui_ui_hover_text(gui_t* gui, const char* hover_text, const char* text, bool force);
// Updates value while clicking or dragging, true once let go so it can be saved. Negative shows
// no stars, for setting many at once.
bool gui_ui_rating(gui_t* gui, const char* id, float32_t* value);
// Hint can be NULL
bool gui_ui_input_text(
    gui_t* gui,
    const char* label,
    const char* hint,
    m_string_ptr str,
    ImGuiInputTextFlags flags);
bool gui_ui_input_text_multiline(
    gui_t* gui,
    const char* label,
    m_string_ptr str,
    ImVec2 size,
    ImGuiInputTextFlags flags);
// Right click menu for text, true if it changed. Not editable only allows copying.
bool gui_ui_text_context(gui_t* gui, m_string_ptr str, bool editable);
// With strftime() in local time, or "Bad format!" like Python
void gui_ui_time_format(const char* format, time_t time, m_string_ptr out);
// Empty for 0, like Python
void gui_ui_timestamp_format(gui_t* gui, timestamp_t timestamp, m_string_ptr out);
