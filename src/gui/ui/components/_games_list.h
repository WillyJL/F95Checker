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
