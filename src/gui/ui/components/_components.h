#pragma once

#include "../../gui.h"

void gui_ui_about_open(gui_t* gui);
void gui_ui_bottom_bar(gui_t* gui);
// NULL for the selected games
void gui_ui_game_context_menu(gui_t* gui, game_t* game);
// Checkboxes for a single game, set and unset buttons for the games when it's NULL
void gui_ui_game_labels_select(gui_t* gui, game_t* game, game_ptr_array_ptr games);
// Moves the games, the current tab is the game's or the one being shown when it's NULL
void gui_ui_game_tab_select(gui_t* gui, game_t* game, game_ptr_array_ptr games);
// Carousel is the games that left and right go through, can be NULL
void gui_ui_game_info_open(gui_t* gui, game_t* game, game_ptr_array_ptr carousel);
// Each one followed by SameLine(), only the ones that apply
void gui_ui_game_icons(gui_t* gui, game_t* game);
void gui_ui_game_archived_icon(gui_t* gui, game_t* game);
void gui_ui_game_updated_icon(gui_t* gui, game_t* game);
void gui_ui_game_unknown_tags_icon(gui_t* gui, game_t* game);
void gui_ui_game_notes_icon(gui_t* gui, game_t* game);
// Shown are the games in the order they are drawn
void gui_ui_game_row(gui_t* gui, game_t* game, game_ptr_array_ptr shown);
// For the item drawn last, drag_drop allows dropping other games on it for manual sorting
void gui_ui_game_hitbox_events(gui_t* gui, game_t* game, game_ptr_array_ptr shown, bool drag_drop);
// While selecting, drawn over the whole game and its widgets
ImU32 gui_ui_game_selected_color(gui_t* gui);
ImU32 gui_ui_game_hovered_color(gui_t* gui, bool active);
typedef struct {
    const char* title;
    // Picks a folder instead of a file
    bool dir;
    // NULL or empty for the working dir, files start in their folder
    const char* start_dir;
    // Called once when the picker is closed by the user, not when replaced or quitting. Path is
    // NULL when cancelled or for a custom button, button is its index or -1.
    void (*callback)(gui_t* gui, const char* path, int32_t button, void* ctx);
    void* ctx;
    // Can be NULL, called once the picker is gone
    void (*ctx_free)(void* ctx);
    // Extra buttons that close the picker
    const char* const* buttons;
    size_t buttons_count;
} gui_file_picker_params_t;
// Only one at a time, opening another replaces it
void gui_ui_file_picker_open(gui_t* gui, const gui_file_picker_params_t* params);
// Picks a file, folder or URI to add like Python, for one game after the other
void gui_ui_games_exe_add(gui_t* gui, game_t* const* games, size_t count);
// Like Python, executable NULL launches the only one or asks which one
void gui_ui_game_launch(gui_t* gui, game_t* game, const char* executable);
void gui_ui_game_open_folder(gui_t* gui, game_t* game, const char* executable);
// Full paths, one per line, executable NULL for all of them
void gui_ui_game_exes_copy(gui_t* gui, game_t* const* games, size_t count, const char* executable);
// Asks for another executable for the ones the app couldn't find
void gui_ui_game_exes_missing(gui_t* gui);
// For paths dropped on the window, true if the picker on top took it
bool gui_ui_file_picker_drop(gui_t* gui, const char* path);
void gui_ui_games_grid(gui_t* gui);
void gui_ui_games_kanban(gui_t* gui);
void gui_ui_games_list(gui_t* gui);
// Adds the threads that aren't in the library yet and tells about it like Python does
void gui_ui_games_add(
    gui_t* gui,
    f95zone_thread_match_array_ptr threads,
    bool force_summary,
    bool open_duplicate);
// Adds what the app imported from bookmarks and shortcuts
void gui_ui_games_imports(gui_t* gui);
// Asks for confirmation if the settings or the count want it
void gui_ui_games_remove(gui_t* gui, game_t* const* games, size_t count);
// Python's open_search_popup(), searching F95zone's Latest Updates for the query right away
void gui_ui_search_open(gui_t* gui, const char* query);
// Python's draw_game_downloads_header(), above the lists of downloads
void gui_ui_game_downloads_header(gui_t* gui, const game_t* game);
// Python's open_ddl_popup(), loading the F95zone donor DDL files of the game
void gui_ui_ddl_open(gui_t* gui, game_t* game);
// Python's rpdl.open_search_popup(), searching RPDL torrents for the game right away
void gui_ui_rpdl_search_open(gui_t* gui, game_t* game);
// Shows and closes the RPDL account popup when a login is needed
void gui_ui_rpdl(gui_t* gui);
// Shows and closes the captcha prompt of F95zone requests, and shows the notifications found
void gui_ui_f95zone(gui_t* gui);
// Opens the updates, API errors and missing threads popups after a refresh
void gui_ui_refresh_results(gui_t* gui);
// Updated games that still exist, in the order the updates popup shows them
void gui_ui_updates_sorted(gui_t* gui, game_ptr_array_ptr out);
void gui_ui_side_bar(gui_t* gui);
void gui_ui_tab_bar(gui_t* gui);
void gui_ui_tag_highlights_open(gui_t* gui);
// Inside the tab's context popup
void gui_ui_tab_context_menu(gui_t* gui, tab_ptr tab);
