#pragma once

#include <plat/plat.h>

#include "../../gui.h"

typedef enum : uint8_t {
    GAMES_LIST_COLUMN_MANUAL_SORT = 0,
    GAMES_LIST_COLUMN_VERSION = 1,
    GAMES_LIST_COLUMN_FINISHED_VERSION = 2,
    GAMES_LIST_COLUMN_INSTALLED_VERSION = 3,
    GAMES_LIST_COLUMN_STATUS_AFTER_NAME = 4,
    GAMES_LIST_COLUMN_SEPARATOR = 5,
    GAMES_LIST_COLUMN_PLAY_BUTTON = 6,
    GAMES_LIST_COLUMN_TYPE = 7,
    GAMES_LIST_COLUMN_NAME = 8,
    GAMES_LIST_COLUMN_DEVELOPER = 9,
    GAMES_LIST_COLUMN_LAST_UPDATED = 10,
    GAMES_LIST_COLUMN_LAST_LAUNCHED = 11,
    GAMES_LIST_COLUMN_ADDED_ON = 12,
    GAMES_LIST_COLUMN_FINISHED_CHECKBOX = 13,
    GAMES_LIST_COLUMN_INSTALLED_CHECKBOX = 14,
    GAMES_LIST_COLUMN_RATING = 15,
    GAMES_LIST_COLUMN_NOTES = 16,
    GAMES_LIST_COLUMN_OPEN_THREAD_BUTTON = 17,
    GAMES_LIST_COLUMN_COPY_LINK_BUTTON = 18,
    GAMES_LIST_COLUMN_OPEN_FOLDER_BUTTON = 19,
    GAMES_LIST_COLUMN_STATUS_OWN_COLUMN = 20,
    GAMES_LIST_COLUMN_SCORE = 21,
    GAMES_LIST_COLUMN_PLAYTIME = 22,
    _GAMES_LIST_COLUMN_MAX = 23,
} games_list_column_t;
typedef struct {
    const char* icon;
    const char* label;
    const char* header;
    ImGuiTableColumnFlags flags;
    bool ghost;
    game_sort_key_t sort_key;
} games_list_column_info_t;
extern const games_list_column_info_t games_list_column[];
// Shown name of the column, without the icon and the id
const char* games_list_column_name(games_list_column_t col, int32_t* len);
// Labels of the Python version's columns in its order, their hashes are the column ids
extern const char* const games_list_python_column_labels[];
extern const size_t games_list_python_column_labels_count;
// The Python version saved column settings under an id from an older Dear ImGui and without
// column ids, so they only match by position. Copies them to id with the ids of Python's columns
// if it has none yet, and leaves Python's for it to keep using.
bool games_list_import_python_settings(ImGuiID python_id, ImGuiID id);
plat_static_assert(
    ARRAY_LEN(((gui_t*)0)->ui_state.columns_enabled) == _GAMES_LIST_COLUMN_MAX,
    "Update the column count too, would you kindly?");

// Versions text after the name, depending on which version columns are enabled
void gui_ui_game_versions_format(
    game_t* game,
    bool version,
    bool finished,
    bool installed,
    m_string_ptr out);

void gui_ui_games_list_tick_columns(gui_t* gui, bool draw_header);

// Sizes shared by all cells of a grid or kanban, depending on the enabled columns
typedef struct {
    float32_t side_indent;
    uint8_t action_items;
    float32_t cluster_pad;
    ImU32 bg_color;
    float32_t frame_height;
    // Fits the icons of the action buttons and checkboxes, expanded also fits their names
    float32_t min_width;
    float32_t min_expand_width;
} gui_game_cell_config_t;
void gui_ui_game_cell_config(gui_t* gui, gui_game_cell_config_t* config);

// Expand adds names to the action buttons. Shown are the games in the order they are drawn.
void gui_ui_game_cell(
    gui_t* gui,
    game_t* game,
    game_ptr_array_ptr shown,
    bool drag_drop,
    float32_t width,
    bool expand,
    float32_t image_height,
    const gui_game_cell_config_t* config);

// Most columns up to max_columns where cells are at least min_width wide, always at least 1
int32_t gui_ui_games_grid_columns(
    float32_t avail,
    float32_t padding,
    int32_t max_columns,
    float32_t min_width,
    float32_t* cell_width);

// Most cells side by side in each column that still fit all columns in avail, at least 1
int32_t gui_ui_games_kanban_cells_per_column(
    float32_t avail,
    float32_t padding,
    float32_t cell_width,
    float32_t spacing,
    float32_t scrollbar,
    int32_t column_count);

// Keeps the same relative scroll when switching display modes, call inside the scrolling table
void gui_ui_games_sync_scroll(gui_t* gui);
