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
} f95checker_t;
