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

void app_setting_changed(f95checker_t* app, db_settings_column_t column);

void app_game_changed(f95checker_t* app, game_t* game, db_games_column_t column);
