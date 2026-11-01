#pragma once

#include "db.h"

#include <dcimgui/dcimgui.h>
#include <json-c/json.h>
#include <plat/plat.h>
#include <sqlite3/sqlite3.h>

typedef enum : uint8_t {
    DB_MESSAGE_TYPE_QUIT,
    DB_MESSAGE_TYPE_BACKUP,

    DB_MESSAGE_TYPE_LOAD_SETTINGS,
    DB_MESSAGE_TYPE_SAVE_SETTING,

    DB_MESSAGE_TYPE_LOAD_GAMES,
    DB_MESSAGE_TYPE_SAVE_GAME,
    DB_MESSAGE_TYPE_CREATE_GAME,
    DB_MESSAGE_TYPE_DELETE_GAME,

    DB_MESSAGE_TYPE_CREATE_GAME_TIMELINE_EVENT,

    DB_MESSAGE_TYPE_LOAD_TABS,
    DB_MESSAGE_TYPE_SAVE_TAB,
    DB_MESSAGE_TYPE_CREATE_TAB,
    DB_MESSAGE_TYPE_DELETE_TAB,

    DB_MESSAGE_TYPE_LOAD_LABELS,
    DB_MESSAGE_TYPE_SAVE_LABEL,
    DB_MESSAGE_TYPE_CREATE_LABEL,
    DB_MESSAGE_TYPE_DELETE_LABEL,

    DB_MESSAGE_TYPE_LOAD_COOKIES,
    DB_MESSAGE_TYPE_SAVE_COOKIES,
} db_message_type_t;

typedef struct {
    db_message_type_t type;
    plat_semaphore_t* done;
    union {
        union {
            struct {
                settings_t* ptr;
                browser_list_ptr browsers;
                tab_list_ptr tabs;
            } settings;
            struct {
                game_ptr_dict_ptr ptr;
                label_list_ptr labels;
                tab_list_ptr tabs;
            } games;
            tab_list_ptr tabs;
            label_list_ptr labels;
            cookie_dict_ptr cookies;
        } load;
        union {
            struct {
                settings_t* ptr;
                db_settings_column_t column;
            } setting;
            struct {
                game_t* ptr;
                db_games_column_t column;
            } game;
            struct {
                tab_ptr ptr;
                db_tabs_column_t column;
            } tab;
            struct {
                label_ptr ptr;
                db_labels_column_t column;
            } label;
            struct {
                cookie_dict_ptr ptr;
            } cookies;
        } save;
        union {
            struct {
                game_ptr_dict_ptr games;
                game_id_t id;
                game_t** out;
            } game;
            struct {
                game_t* game;
                game_timeline_event_type_t type;
                m_string_list_ptr arguments;
                game_timeline_event_ptr* out;
            } game_timeline_event;
            struct {
                tab_list_ptr tabs;
                tab_ptr* out;
            } tab;
            struct {
                label_list_ptr labels;
                label_ptr* out;
            } label;
        } create;
        union {
            struct {
                game_t* ptr;
                game_ptr_dict_ptr games;
            } game;
            struct {
                tab_ptr ptr;
                tab_list_ptr tabs;
            } tab;
            struct {
                label_ptr ptr;
                label_list_ptr labels;
            } label;
        } delete;
    };
} db_message_t;
#define M_OPL_db_message_t() M_POD_OPLIST

// TODO: check if 100 queue is really useful
M_BUFFER_DEF(db_message_queue, db_message_t, 100, M_BUFFER_QUEUE)
#define M_OPL_db_message_queue_t() M_BUFFER_OPLIST(db_message_queue, M_OPL_db_message_t())

struct db_t {
    plat_path_t* path;
    sqlite3* conn;
    const char* name;
    plat_thread_t* thread;
    db_message_queue_t queue;
    bool did_migration_backup;
};

#define db_assert(db, res, exp, s)                                              \
    do {                                                                        \
        if((res) != (exp)) {                                                    \
            plat_crash("%s: %d %s", s, (int)(res), sqlite3_errmsg((db)->conn)); \
        }                                                                       \
    } while(0)

void db_create_table(db_t* db, const db_table_t* table);
void db_append_column_names(m_string_ptr sql, const db_table_t* table);

#define sqlite3_column_count(pStmt)    (size_t)sqlite3_column_count(pStmt)
#define sqlite3_column_text(pStmt, i)  (const char*)sqlite3_column_text(pStmt, i)
#define sqlite3_column_float(pStmt, i) (float32_t) sqlite3_column_double(pStmt, i)
#define sqlite3_column_json(pStmt, i)  json_tokener_parse(sqlite3_column_text(pStmt, i))
ImColor4 sqlite3_column_imcolor4(sqlite3_stmt* stmt, int32_t col);
#define sqlite3_bind_float(pStmt, i, rValue) sqlite3_bind_double(pStmt, i, (float64_t)rValue)
#define sqlite3_bind_mstring(pStmt, i, str) \
    sqlite3_bind_text(pStmt, i, m_string_get_cstr(str), -1, SQLITE_TRANSIENT)
#define sqlite3_bind_json(pStmt, i, json)                             \
    sqlite3_bind_text(                                                \
        pStmt,                                                        \
        i,                                                            \
        json_object_to_json_string_ext(                               \
            json,                                                     \
            JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_NOSLASHESCAPE), \
        -1,                                                           \
        SQLITE_TRANSIENT)
#define json_object_object_add_unique(obj, key, val) \
    json_object_object_add_ex(obj, key, val, JSON_C_OBJECT_ADD_KEY_IS_NEW)
int32_t sqlite3_bind_imcolor4(sqlite3_stmt* stmt, int32_t param, ImColor4 im_color);

void db_do_load_cookies(db_t* db, cookie_dict_ptr cookies);
void db_do_save_cookies(db_t* db, cookie_dict_ptr cookies);

void db_do_load_game_timeline_events(db_t* db, game_ptr_dict_ptr games);
game_timeline_event_ptr db_do_create_game_timeline_event(
    db_t* db,
    game_t* game,
    game_timeline_event_type_t type,
    m_string_list_ptr arguments);
void db_do_delete_game_timeline_events(db_t* db, game_id_t game_id);

void db_do_load_games(db_t* db, game_ptr_dict_ptr games, label_list_ptr labels, tab_list_ptr tabs);
void db_do_save_game(db_t* db, game_t* game, db_games_column_t column);
game_t* db_do_create_game(db_t* db, game_ptr_dict_ptr games, game_id_t id);
void db_do_delete_game(db_t* db, game_t* game, game_ptr_dict_ptr games);

void db_do_load_labels(db_t* db, label_list_ptr labels);
void db_do_save_label(db_t* db, label_ptr label, db_labels_column_t column);
label_ptr db_do_create_label(db_t* db, label_list_ptr labels);
void db_do_delete_label(db_t* db, label_ptr label, label_list_ptr labels);

void db_do_load_settings(
    db_t* db,
    settings_t* settings,
    browser_list_ptr browsers,
    tab_list_ptr tabs);
void db_do_save_setting(db_t* db, settings_t* settings, db_settings_column_t column);

void db_do_load_tabs(db_t* db, tab_list_ptr tabs);
void db_do_save_tab(db_t* db, tab_ptr tab, db_tabs_column_t column);
tab_ptr db_do_create_tab(db_t* db, tab_list_ptr tabs);
void db_do_delete_tab(db_t* db, tab_ptr tab, tab_list_ptr tabs);
