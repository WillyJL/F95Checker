#pragma once

#include "../../gui.h"

bool gui_ui_checkbox(gui_t* gui, const char* label, bool* value);
// Colored like a tag, with optional hover and click
void gui_ui_framed_text_begin(gui_t* gui, ImColor4 color, bool interaction);
void gui_ui_framed_text_end(gui_t* gui, bool interaction);
void gui_ui_datestamp(gui_t* gui, datestamp_t datestamp, const char* alt);
// Alt is used for 0 when not NULL
void gui_ui_datestamp_format(gui_t* gui, datestamp_t datestamp, const char* alt, m_string_ptr out);
void gui_ui_game_added_on(gui_t* gui, game_t* game);
// Archiving also clears the updated flag, like Python
void gui_ui_game_set_archived(gui_t* gui, game_t* game, bool archived);
// Full refresh of the games, unless a refresh is already running
void gui_ui_games_recheck(gui_t* gui, game_t* const* games, size_t count);
void gui_ui_game_copy_url_button(gui_t* gui, game_t* game, const char* label);
void gui_ui_game_developer(gui_t* gui, game_t* game);
// Adds the timeline event and saves, if it changed
void gui_ui_game_set_finished(gui_t* gui, game_t* game, bool finished);
void gui_ui_game_finished_checkbox(gui_t* gui, game_t* game, const char* label);
// Adds the timeline event and saves, if it changed
void gui_ui_game_installed_checkbox(gui_t* gui, game_t* game, const char* label);
// Small is for next to a line of text, and implies short names
void gui_ui_game_labels(gui_t* gui, game_t* game, bool wrap, bool small, bool short_name);
void gui_ui_game_tags(gui_t* gui, game_t* game);
// The game's tab, right click moves it to another
void gui_ui_game_tab(gui_t* gui, game_t* game);
void gui_ui_game_last_launched(gui_t* gui, game_t* game);
void gui_ui_game_last_updated(gui_t* gui, game_t* game);
// Whether an image of size at the cursor is shown, or up to a screen away with preload nearby
bool gui_ui_image_near(gui_t* gui, ImVec2 size);
// Cover filling size, cropped to it unless fit images is on, like Python. Shows why if it's
// missing. False when not drawn because it's offscreen.
bool gui_ui_game_image(gui_t* gui, game_t* game, ImVec2 size, float32_t rounding, ImDrawFlags flags);
// Centered text explaining why an image can't be shown, like Python's draw_game_image_error()
void gui_ui_image_error(gui_t* gui, const char* text, const char* hover_text, ImVec2 size);
// While it's loading
void gui_ui_image_placeholder(ImVec2 size, float32_t rounding, ImDrawFlags flags);
// Of the loaded cover in pixels, false until it is
bool gui_ui_game_image_size(gui_t* gui, game_t* game, ImVec2* size);
// Rect and uvs to draw an image of a size in out, from min to max
void gui_ui_image_crop(
    ImVec2 image,
    ImVec2 out,
    bool fit,
    ImVec2* min,
    ImVec2* max,
    ImVec2* uv_min,
    ImVec2* uv_max);
// Shrinks the rect and uvs to the part inside the image and above loaded, its height that's
// uploaded so far, keeping only the outer corners of the rounded ones in flags. False if none of
// it is.
bool gui_ui_image_visible(
    ImVec2* min,
    ImVec2* max,
    ImVec2* uv_min,
    ImVec2* uv_max,
    ImDrawFlags* flags,
    float32_t loaded);
// Shift and the wheel zooms the magnifier, alt and the wheel resizes it
void gui_ui_image_zoom_wheel(gui_t* gui, float32_t wheel, bool shift, bool alt);
// Colors the text like the executables and launch state, and says Starting or Playing instead of
// Play in the label unless NULL. Returns the colors to pop.
int32_t gui_ui_game_launch_style(
    gui_t* gui,
    const game_t* game,
    const char* executable,
    m_string_ptr label);
// Executable NULL for all of them
void gui_ui_game_launch_button(gui_t* gui, game_t* game, const char* label, const char* executable);
void gui_ui_game_name(gui_t* gui, game_t* game);
// Only the first line, width 0 fills the available space
void gui_ui_game_notes(gui_t* gui, game_t* game, float32_t width);
void gui_ui_game_open_folder_button(
    gui_t* gui,
    game_t* game,
    const char* label,
    const char* executable);
void gui_ui_game_open_url_button(gui_t* gui, game_t* game, const char* label);
void gui_ui_game_playtime(gui_t* gui, game_t* game);
void gui_ui_game_rating(gui_t* gui, game_t* game);
void gui_ui_game_remove_button(gui_t* gui, game_t* game, const char* label);
void gui_ui_game_status(gui_t* gui, game_t* game);
void gui_ui_game_score(gui_t* gui, game_t* game);
// Wide ones all have the same width and line up with text
void gui_ui_game_type(gui_t* gui, game_t* game, bool wide);
float32_t gui_ui_game_type_width(gui_t* gui);
// Search box and list of icons, true when one was picked. Focuses the search when appearing.
bool gui_ui_icon_picker(gui_t* gui, m_string_ptr search, const char** picked, bool keep_open);
// By part of the name ignoring case, or by the icon itself
bool gui_ui_icon_picker_match(const mdi_name_t* entry, const char* search);
// Short shows the initials, and the full name when hovered
void gui_ui_label(gui_t* gui, label_ptr label, bool short_name);
// Change highlight cycles through the highlights with right click
void gui_ui_tag(gui_t* gui, game_tag_t tag, bool quick_filter, bool change_highlight);
bool gui_ui_tag_search_match(game_tag_t tag, const char* search);
// All tags matching the search, wrapped
void gui_ui_tags_search(gui_t* gui, const char* search, bool quick_filter, bool change_highlight);
// NULL for the first tab
void gui_ui_tab(gui_t* gui, tab_ptr tab);
void gui_ui_tab_name(gui_t* gui, tab_ptr tab, m_string_ptr out);
// Shows hover_text in a tooltip when the last item or this text is hovered. Text can be NULL to use
// the last item, force shows it regardless.
void gui_ui_hover_text(gui_t* gui, const char* hover_text, const char* text, bool force);
// Material Design's spinning arc for waiting without known progress, drawn without taking space
void gui_ui_spinner(gui_t* gui, ImVec2 center, float32_t radius, ImU32 color);
// Angles of the arc in radians at a time in seconds, end is always after start
void gui_ui_spinner_arc(float64_t time, float32_t* start, float32_t* end);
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
// With an x inside the right end to clear it, which counts as an edit
bool gui_ui_input_text_ex(
    gui_t* gui,
    const char* label,
    const char* hint,
    m_string_ptr str,
    ImGuiInputTextFlags flags,
    bool clear_button);
bool gui_ui_input_text_multiline(
    gui_t* gui,
    const char* label,
    m_string_ptr str,
    ImVec2 size,
    ImGuiInputTextFlags flags);
// Right click menu for text, true if it changed. Not editable only allows copying.
bool gui_ui_text_context(gui_t* gui, m_string_ptr str, bool editable);
// Icons adds a submenu to append icons, when editable
bool gui_ui_text_context_ex(gui_t* gui, m_string_ptr str, bool editable, bool icons);
// With strftime() in local time, or "Bad format!" like Python
void gui_ui_time_format(const char* format, time_t time, m_string_ptr out);
// Empty for 0, like Python
void gui_ui_timestamp_format(gui_t* gui, timestamp_t timestamp, m_string_ptr out);
