#pragma once

#include <plat/plat.h>

#include "tables/_tables.h"

#include "game/game.h"
#include "settings/settings.h"
#include "types/cookie.h"
#include "types/label.h"
#include "types/tab.h"

#define DB_FILE_NAME "temp.sqlite3" // TODO: change when its ready

typedef struct db_t db_t;

// A new db starts at version, the latest the app upgrades older ones to. NULL with why in error if
// it can't be opened, also if a newer version wrote it, as columns this one doesn't know would be
// dropped.
db_t* db_init(plat_path_t* data_dir, uint32_t version, m_string_ptr error);
// Of the data, for upgrades that columns alone can't tell. Kept in the file header, as Python drops
// columns it doesn't know but leaves that alone, so it's 0 for all dbs written by Python.
uint32_t db_version(db_t* db);
void db_set_version(db_t* db, uint32_t version);
// To their defaults, backed up first like schema migrations
void db_reset_settings(db_t* db, const db_settings_column_t* columns, size_t count);

void db_backup(db_t* db);

void db_load_settings(db_t* db, settings_t* settings, browser_list_ptr browsers, tab_list_ptr tabs);
void db_save_setting(db_t* db, settings_t* settings, db_settings_column_t column);

void db_load_games(db_t* db, game_ptr_dict_ptr games, label_list_ptr labels, tab_list_ptr tabs);
void db_save_game(db_t* db, game_t* game, db_games_column_t column);
// Negative id creates a custom game
game_t* db_create_game(db_t* db, game_id_t id);
void db_delete_game(db_t* db, game_id_t id);
// Also moves the game's timeline events
void db_change_game_id(db_t* db, game_id_t old_id, game_id_t new_id);

game_timeline_event_ptr db_create_game_timeline_event(
    db_t* db,
    game_t* game,
    game_timeline_event_type_t type,
    m_string_list_ptr arguments);

void db_load_tabs(db_t* db, tab_list_ptr tabs);
void db_save_tab(db_t* db, tab_ptr tab, db_tabs_column_t column);
void db_create_tab(db_t* db, tab_ptr tab);
void db_delete_tab(db_t* db, tab_id_t id);

void db_load_labels(db_t* db, label_list_ptr labels);
void db_save_label(db_t* db, label_ptr label, db_labels_column_t column);
void db_create_label(db_t* db, label_ptr label);
void db_delete_label(db_t* db, label_id_t id);

void db_load_cookies(db_t* db, cookie_dict_ptr cookies);
void db_save_cookies(db_t* db, cookie_dict_ptr cookies);

void db_free(db_t* db);
