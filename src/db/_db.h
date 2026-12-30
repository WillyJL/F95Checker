#pragma once

#include "db.h"

#include <dcimgui/dcimgui.h>
#include <json-c/json.h>
#include <plat/plat.h>
#include <sqlite3/sqlite3.h>

#define PFX "Db"

typedef enum : uint8_t {
    DB_MESSAGE_TYPE_QUIT,
    DB_MESSAGE_TYPE_BACKUP,
    DB_MESSAGE_TYPE_SET_VERSION,

    DB_MESSAGE_TYPE_RESET_SETTINGS,

    DB_MESSAGE_TYPE_SAVE_COLUMN,

    DB_MESSAGE_TYPE_LOAD_SETTINGS,

    DB_MESSAGE_TYPE_LOAD_GAMES,
    DB_MESSAGE_TYPE_CREATE_GAME,
    DB_MESSAGE_TYPE_DELETE_GAME,
    DB_MESSAGE_TYPE_CHANGE_GAME_ID,

    DB_MESSAGE_TYPE_CREATE_GAME_TIMELINE_EVENT,

    DB_MESSAGE_TYPE_LOAD_TABS,
    DB_MESSAGE_TYPE_CREATE_TAB,
    DB_MESSAGE_TYPE_DELETE_TAB,

    DB_MESSAGE_TYPE_LOAD_LABELS,
    DB_MESSAGE_TYPE_CREATE_LABEL,
    DB_MESSAGE_TYPE_DELETE_LABEL,

    DB_MESSAGE_TYPE_LOAD_COOKIES,
    DB_MESSAGE_TYPE_SAVE_COOKIES,
} db_message_type_t;

typedef enum : uint8_t {
    DB_VALUE_TYPE_NULL,
    DB_VALUE_TYPE_INT,
    DB_VALUE_TYPE_FLOAT,
    DB_VALUE_TYPE_TEXT,
} db_value_type_t;

// Owns its text, so it can be sent to the db thread without touching the object it came from
typedef struct {
    db_value_type_t type;
    union {
        int64_t i;
        float64_t f;
        char* text;
    };
} db_value_t;

#define db_value_null()   ((db_value_t){.type = DB_VALUE_TYPE_NULL})
#define db_value_int(x)   ((db_value_t){.type = DB_VALUE_TYPE_INT, .i = (x)})
#define db_value_float(x) ((db_value_t){.type = DB_VALUE_TYPE_FLOAT, .f = (x)})
#define db_value_mstring(x) \
    ((db_value_t){.type = DB_VALUE_TYPE_TEXT, .text = strdup(m_string_get_cstr(x))})
db_value_t db_value_json(json_object* json);
db_value_t db_value_imcolor4(ImColor4 im_color);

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
                const db_table_t* table;
                size_t index;
                int64_t row_id;
                db_value_t value;
            } column;
            struct {
                cookie_dict_ptr ptr;
            } cookies;
        } save;
        union {
            struct {
                game_id_t id;
                game_t** out;
            } game;
            struct {
                game_t* game;
                game_timeline_event_type_t type;
                m_string_list_ptr arguments;
                game_timeline_event_ptr* out;
            } game_timeline_event;
            tab_ptr tab;
            label_ptr label;
        } create;
        union {
            game_id_t game;
            tab_id_t tab;
            label_id_t label;
        } delete;
        struct {
            game_id_t old_id;
            game_id_t new_id;
        } change_game_id;
        uint32_t version;
        struct {
            const db_settings_column_t* columns;
            size_t count;
        } reset_settings;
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
    uint32_t version;
};

#define db_assert(db, res, exp, s)                                              \
    do {                                                                        \
        if((res) != (exp)) {                                                    \
            plat_crash("%s: %d %s", s, (int)(res), sqlite3_errmsg((db)->conn)); \
        }                                                                       \
    } while(0)

void db_create_table(db_t* db, const db_table_t* table);
// Backs up the db before its first migration, then logs this one
PLAT_PRINTF(2) void db_migration_prelude(db_t* db, const char* format, ...);
void db_save_column(
    db_t* db,
    const db_table_t* table,
    size_t column,
    int64_t row_id,
    db_value_t value);
void db_append_column_names(m_string_ptr sql, const db_table_t* table);

#define sqlite3_column_count(pStmt)    (size_t)sqlite3_column_count(pStmt)
#define sqlite3_column_text(pStmt, i)  (const char*)sqlite3_column_text(pStmt, i)
#define sqlite3_column_float(pStmt, i) (float32_t) sqlite3_column_double(pStmt, i)
#define sqlite3_column_json(pStmt, i)  json_tokener_parse(sqlite3_column_text(pStmt, i))
ImColor4 sqlite3_column_imcolor4(sqlite3_stmt* stmt, int32_t col);
// Python wrote plain values as {"": value}, which means the current OS
json_object* sqlite3_column_json_os_dict(sqlite3_stmt* stmt, int32_t col);
json_object* db_json_os_dict_get(json_object* json, plat_os_t os);
void db_json_os_dict_add(json_object* json, plat_os_t os, json_object* value);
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

void db_do_load_cookies(db_t* db, cookie_dict_ptr cookies);
void db_do_save_cookies(db_t* db, cookie_dict_ptr cookies);

void db_do_load_game_timeline_events(db_t* db, game_ptr_dict_ptr games);
game_timeline_event_ptr db_do_create_game_timeline_event(
    db_t* db,
    game_t* game,
    game_timeline_event_type_t type,
    m_string_list_ptr arguments);
void db_do_delete_game_timeline_events(db_t* db, game_id_t game_id);
void db_do_move_game_timeline_events(db_t* db, game_id_t old_id, game_id_t new_id);

void db_do_load_games(db_t* db, game_ptr_dict_ptr games, label_list_ptr labels, tab_list_ptr tabs);
game_t* db_do_create_game(db_t* db, game_id_t id);
void db_do_delete_game(db_t* db, game_id_t id);
void db_do_change_game_id(db_t* db, game_id_t old_id, game_id_t new_id);

void db_do_load_labels(db_t* db, label_list_ptr labels);
void db_do_create_label(db_t* db, label_ptr label);
void db_do_delete_label(db_t* db, label_id_t id);

void db_do_reset_settings(db_t* db, const db_settings_column_t* columns, size_t count);
void db_do_load_settings(
    db_t* db,
    settings_t* settings,
    browser_list_ptr browsers,
    tab_list_ptr tabs);

void db_do_load_tabs(db_t* db, tab_list_ptr tabs);
void db_do_create_tab(db_t* db, tab_ptr tab);
void db_do_delete_tab(db_t* db, tab_id_t id);
