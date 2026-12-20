#pragma once

#include "browser/browser.h"
#include "db/db.h"
#include "game/game.h"
#include "settings/settings.h"
#include "types/cookie.h"
#include "types/label.h"
#include "types/tab.h"

typedef struct gui_t gui_t;

typedef struct f95checker_t {
    browser_list_t browsers;
    db_t* db;
    game_ptr_dict_t games;
    gui_t* gui;
    settings_t* settings;
    cookie_dict_t cookies;
    label_list_t labels;
    tab_list_t tabs;

    // Bumped whenever games change in a way that views built from them need to know about
    uint32_t games_generation;
} f95checker_t;

// Returns false if the app can't start, app must not be freed then
bool app_init(f95checker_t* app);
void app_free(f95checker_t* app);

void app_setting_changed(f95checker_t* app, db_settings_column_t column);

// Negative id creates a custom game with the next free custom id
game_t* app_game_create(f95checker_t* app, game_id_t id);
void app_game_changed(f95checker_t* app, game_t* game, db_games_column_t column);
void app_game_delete(f95checker_t* app, game_t* game);

tab_ptr app_tab_create(f95checker_t* app);
void app_tab_changed(f95checker_t* app, tab_ptr tab, db_tabs_column_t column);
void app_tab_move_after(f95checker_t* app, tab_ptr tab, tab_ptr after);
void app_tab_delete(f95checker_t* app, tab_ptr tab);
void app_tabs_update_positions(f95checker_t* app);

label_ptr app_label_create(f95checker_t* app);
void app_label_changed(f95checker_t* app, label_ptr label, db_labels_column_t column);
void app_label_delete(f95checker_t* app, label_ptr label);
void app_labels_update_positions(f95checker_t* app);
