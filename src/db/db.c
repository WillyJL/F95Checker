#include "db.h"

#include "_db.h"

#include <plat/_plat_app.h>

#define DB_THREAD_STACK (1024 * 1024)

static plat_thread_result_t db_thread(void* ctx);
static bool db_handle_message(db_t* db, db_message_t* message);

static uint32_t db_read_version(db_t* db) {
    sqlite3_stmt* stmt;
    int32_t res = sqlite3_prepare_v2(db->conn, "PRAGMA user_version", -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");
    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
    const uint32_t version = (uint32_t)sqlite3_column_int64(stmt, 0);
    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");
    return version;
}

static void db_write_version(db_t* db, uint32_t version) {
    char sql[64];
    snprintf(sql, sizeof(sql), "PRAGMA user_version = %" PRIu32, version);
    const int32_t res = sqlite3_exec(db->conn, sql, NULL, NULL, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_exec()");
}

static bool db_is_empty(db_t* db) {
    sqlite3_stmt* stmt;
    int32_t
        res = sqlite3_prepare_v2(db->conn, "SELECT COUNT(*) FROM sqlite_master", -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");
    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
    const bool empty = sqlite3_column_int(stmt, 0) == 0;
    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");
    return empty;
}

db_t* db_init(plat_path_t* data_dir, uint32_t version, m_string_ptr error) {
    db_t* db = malloc(sizeof(db_t));
    int32_t res;

    res = sqlite3_initialize();
    if(res != SQLITE_OK) {
        PLAT_LOG_E(PFX, "sqlite3_initialize(): %s", sqlite3_errstr(res));
        free(db);
        return NULL;
    }

    db->path = plat_path_dup(data_dir);
    plat_path_mkdir(db->path, true);
    plat_path_join(db->path, DB_FILE_NAME);
    res = sqlite3_open(plat_path_cstr(db->path), &db->conn);

    if(res != SQLITE_OK) {
        PLAT_LOG_E(PFX, "sqlite3_open(): %s", sqlite3_errmsg(db->conn));
        m_string_printf(
            error,
            "Can't open the database at %s: %s",
            plat_path_cstr(db->path),
            sqlite3_errmsg(db->conn));
        sqlite3_close(db->conn);
        plat_path_free(db->path);
        free(db);
        return NULL;
    }

    PLAT_LOG_D(PFX, "Opened '%s'", plat_path_cstr(db->path));
    // Before anything is changed in it
    const bool empty = db_is_empty(db);
    const uint32_t found = empty ? version : db_read_version(db);
    if(found > version) {
        PLAT_LOG_E(PFX, "Data version %" PRIu32 " is newer than %" PRIu32, found, version);
        m_string_printf(
            error,
            "The database at %s was used by a newer version of " PLAT_APP_NAME
            ", which this one (v" PLAT_APP_VERSION ") could lose data from. Update " PLAT_APP_NAME
            " to keep using it.",
            plat_path_cstr(db->path));
        sqlite3_close(db->conn);
        plat_path_free(db->path);
        free(db);
        return NULL;
    }
    db->name = strdup(sqlite3_db_name(db->conn, 0));

    // Use WAL mode for more efficient writes
    res = sqlite3_exec(db->conn, "PRAGMA journal_mode=WAL", NULL, NULL, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_exec()");

    // Consolidate WAL into DB every 100 frames, usually means ~100 write operations
    res = sqlite3_wal_autocheckpoint(db->conn, 100);
    db_assert(db, res, SQLITE_OK, "sqlite3_wal_autocheckpoint()");

    db->did_migration_backup = false;
    // Created with the current defaults, there is nothing to upgrade
    if(empty) {
        db_write_version(db, version);
    }
    db->version = found;
    PLAT_LOG_D(PFX, "Data version %" PRIu32, db->version);
    db_message_queue_init(db->queue, 100);
    db->thread = plat_thread_start("db", db_thread, db, DB_THREAD_STACK);

    return db;
}

static void db_send_message_async(db_t* db, db_message_t message) {
    // Messages from the db thread to itself are handled inline, queueing could deadlock if full
    if(plat_thread_get_current() == db->thread) {
        db_handle_message(db, &message);
        return;
    }
    db_message_queue_push(db->queue, message);
}

static void db_send_message_blocking(db_t* db, db_message_t message) {
    if(plat_thread_get_current() == db->thread) {
        db_handle_message(db, &message);
        return;
    }
    message.done = plat_semaphore_alloc(1, 0);
    db_send_message_async(db, message);
    plat_semaphore_take(message.done, PLAT_TIMEOUT_FOREVER);
    plat_semaphore_free(message.done);
}

static void db_append_backup_id(m_string_ptr str) {
    plat_time_spec_t ts = plat_time_get_real();
    struct tm tm;
    localtime_r(&ts.tv_sec, &tm);
    m_string_t id_str;
    m_string_init_printf(
        id_str,
        "_v%s_%04d%02d%02d_%02d%02d%02d_%ld",
        PLAT_APP_VERSION,
        tm.tm_year + 1900,
        tm.tm_mon + 1,
        tm.tm_mday,
        tm.tm_hour,
        tm.tm_min,
        tm.tm_sec,
        ts.tv_nsec);
    m_string_replace_all_cstr(id_str, ".", "");
    m_string_cat(str, id_str);
    m_string_clear(id_str);
}

void db_backup(db_t* db) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_BACKUP,
    };
    db_send_message_blocking(db, message);
}

uint32_t db_version(db_t* db) {
    return db->version;
}

void db_set_version(db_t* db, uint32_t version) {
    db->version = version;
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_SET_VERSION,
        .version = version,
    };
    db_send_message_async(db, message);
}

void db_reset_settings(db_t* db, const db_settings_column_t* columns, size_t count) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_RESET_SETTINGS,
        .reset_settings = {.columns = columns, .count = count},
    };
    db_send_message_blocking(db, message);
}

static void db_do_backup(db_t* db) {
    int32_t res;

    res = sqlite3_wal_checkpoint_v2(db->conn, db->name, SQLITE_CHECKPOINT_TRUNCATE, NULL, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_wal_checkpoint_v2()");

    PLAT_LOG_D(PFX, "Saving backup...");
    plat_path_t* backup = plat_path_dup(db->path);
    m_string_t name;
    m_string_init_set(name, plat_path_name(backup));
    db_append_backup_id(name);
    plat_path_set_name(backup, m_string_get_cstr(name));
    m_string_clear(name);

    m_bstring_t bytes;
    m_bstring_init(bytes);
    if(plat_path_read_bytes(db->path, bytes) && plat_path_write_bytes(backup, bytes)) {
        PLAT_LOG_I(PFX, "Saved DB backup: %s", plat_path_cstr(backup));
    } else {
        PLAT_LOG_E(PFX, "DB backup failed: %s", plat_path_cstr(backup));
    }
    m_bstring_clear(bytes);

    plat_path_free(backup);
}

void db_append_column_names(m_string_ptr sql, const db_table_t* table) {
    for(size_t col = 0; col < table->columns_count; col++) {
        m_string_cat(sql, table->columns[col].name);
        m_string_cat(sql, ",");
    }
    m_string_strim(sql, ",");
}

// Text defaults count as the same quoted either way, Python writes them with double quotes
static bool db_def_equal(const char* a, const char* b) {
    const size_t a_len = strlen(a);
    const size_t b_len = strlen(b);
    const bool a_text = a_len >= 2 && (a[0] == '\'' || a[0] == '"') && a[a_len - 1] == a[0];
    const bool b_text = b_len >= 2 && (b[0] == '\'' || b[0] == '"') && b[b_len - 1] == b[0];
    if(a_text && b_text) {
        return a_len == b_len && memcmp(a + 1, b + 1, a_len - 2) == 0;
    }
    return strcasecmp(a, b) == 0;
}

static void db_append_column_spec(m_string_ptr sql, const db_column_t* column) {
    m_string_cat_printf(sql, "%s %s", column->name, column->type);
    if(column->def) {
        m_string_cat_printf(sql, " DEFAULT %s", column->def);
    }
    if(column->primary_key) {
        m_string_cat(sql, " PRIMARY KEY");
        if(column->autoincrement) {
            m_string_cat(sql, " AUTOINCREMENT");
        }
    }
    if(column->extra) {
        m_string_cat_printf(sql, " %s", column->extra);
    }
}

void db_migration_prelude(db_t* db, const char* format, ...) {
    if(!db->did_migration_backup) {
        PLAT_LOG_I(PFX, "Saving DB backup before migration...");
        db_do_backup(db);
        db->did_migration_backup = true;
    }
    m_string_t message;
    m_string_init_set(message, "DB migration: ");
    va_list args;
    va_start(args, format);
    m_string_cat_vprintf(message, format, args);
    va_end(args);
    PLAT_LOG_I(PFX, "%s", m_string_get_cstr(message));
    m_string_clear(message);
}

void db_create_table(db_t* db, const db_table_t* table) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);
    sqlite3_stmt* stmt;

    // Create table
    m_string_printf(sql, "CREATE TABLE IF NOT EXISTS %s (", table->name);
    for(size_t col = 0; col < table->columns_count; col++) {
        const db_column_t* column = &table->columns[col];
        db_append_column_spec(sql, column);
        m_string_cat(sql, ",");
    }
    m_string_strim(sql, ",");
    m_string_cat(sql, ")");

    res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_exec()");

    // Rename columns
    for(size_t ren = 0; ren < table->renames_count; ren++) {
        const db_rename_t* rename = &table->renames[ren];
        res = sqlite3_table_column_metadata(
            db->conn,
            db->name,
            table->name,
            rename->prev,
            NULL,
            NULL,
            NULL,
            NULL,
            NULL);
        if(res == SQLITE_ERROR) {
            continue; // Doesn't exist, nothing to rename
        }
        res = sqlite3_table_column_metadata(
            db->conn,
            db->name,
            table->name,
            rename->name,
            NULL,
            NULL,
            NULL,
            NULL,
            NULL);
        if(res == SQLITE_OK) {
            continue; // New one exists already, old one gets removed below
        }
        db_migration_prelude(
            db,
            "Renaming '%s.%s' to '%s.%s'",
            table->name,
            rename->prev,
            table->name,
            rename->name);

        m_string_printf(
            sql,
            "ALTER TABLE %s RENAME COLUMN %s TO %s",
            table->name,
            rename->prev,
            rename->name);
        res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
        db_assert(db, res, SQLITE_OK, "sqlite3_exec()");
    }

    // Add columns
    for(size_t col = 0; col < table->columns_count; col++) {
        const db_column_t* column = &table->columns[col];
        res = sqlite3_table_column_metadata(
            db->conn,
            db->name,
            table->name,
            column->name,
            NULL,
            NULL,
            NULL,
            NULL,
            NULL);
        if(res == SQLITE_OK) {
            continue; // Already exists, nothing to add
        }
        db_migration_prelude(db, "Adding '%s.%s'", table->name, column->name);

        m_string_printf(sql, "ALTER TABLE %s ADD COLUMN ", table->name);
        db_append_column_spec(sql, column);
        res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
        db_assert(db, res, SQLITE_OK, "sqlite3_exec()");
    }

    // Remove columns
    m_string_printf(sql, "PRAGMA table_info(%s)", table->name);
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    // Statement must be finalized before migrating, backup needs a WAL checkpoint
    m_string_list_t unknown_columns;
    m_string_list_init(unknown_columns);
    while((res = sqlite3_step(stmt)) != SQLITE_DONE) {
        db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
        const char* found_column = sqlite3_column_text(stmt, 1);
        bool is_known = false;
        for(size_t col = 0; col < table->columns_count; col++) {
            const db_column_t* known_column = &table->columns[col];
            if(strcmp(known_column->name, found_column) == 0) {
                is_known = true;
                break;
            }
        }
        if(is_known) {
            continue; // Should exist, nothing to remove
        }
        m_string_set(*m_string_list_push_back_new(unknown_columns), found_column);
    }

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    for each(m_string_t*, unknown_column, m_string_list_t, unknown_columns) {
        const char* found_column = m_string_get_cstr(*unknown_column);
        db_migration_prelude(db, "Removing '%s.%s'", table->name, found_column);

        m_string_printf(sql, "ALTER TABLE %s DROP COLUMN %s", table->name, found_column);
        res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
        db_assert(db, res, SQLITE_OK, "sqlite3_exec()");
    }
    m_string_list_clear(unknown_columns);

    // Update column defs
    m_string_printf(sql, "PRAGMA table_info(%s)", table->name);
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    bool recreate = false;
    while((res = sqlite3_step(stmt)) != SQLITE_DONE) {
        db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
        const char* found_column = sqlite3_column_text(stmt, 1);
        const db_column_t* column = NULL;
        for(size_t col = 0; col < table->columns_count; col++) {
            const db_column_t* known_column = &table->columns[col];
            if(strcmp(known_column->name, found_column) == 0) {
                column = known_column;
                break;
            }
        }
        plat_assert(column != NULL);

        const char* found_type = sqlite3_column_text(stmt, 2);
        const char* found_def = sqlite3_column_text(stmt, 4);
        bool changed_type = (column->type == NULL) != (found_type == NULL);
        bool changed_def = (column->def == NULL) != (found_def == NULL);
        if(column->type != NULL && found_type != NULL) {
            changed_type = strcasecmp(column->type, found_type) != 0;
        }
        if(column->def != NULL && found_def != NULL) {
            changed_def = !db_def_equal(column->def, found_def);
        }
        bool changed_primary_key = column->primary_key != (sqlite3_column_int(stmt, 5) != 0);

        if(changed_type || changed_def || changed_primary_key) {
            recreate = true;
            break;
        }
    }

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    if(recreate) {
        db_migration_prelude(db, "Recreating '%s' table with new types/defaults", table->name);

        m_string_t table_temp;
        m_string_init_printf(table_temp, "%s_temp", table->name);
        db_append_backup_id(table_temp);

        m_string_printf(
            sql,
            "ALTER TABLE %s RENAME TO %s",
            table->name,
            m_string_get_cstr(table_temp));
        res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
        db_assert(db, res, SQLITE_OK, "sqlite3_exec()");

        db_create_table(db, table);

        m_string_printf(sql, "INSERT INTO %s (", table->name);
        db_append_column_names(sql, table);
        m_string_cat(sql, ") SELECT ");
        db_append_column_names(sql, table);
        m_string_cat_printf(sql, " FROM %s", m_string_get_cstr(table_temp));
        res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
        db_assert(db, res, SQLITE_OK, "sqlite3_exec()");

        m_string_printf(sql, "DROP TABLE %s", m_string_get_cstr(table_temp));
        res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
        db_assert(db, res, SQLITE_OK, "sqlite3_exec()");

        m_string_clear(table_temp);
    }

    m_string_clear(sql);
}

ImColor4 sqlite3_column_imcolor4(sqlite3_stmt* stmt, int32_t col) {
    const char* hex_color = sqlite3_column_text(stmt, col);
    uint8_t r, g, b, a = 255;
    int32_t res = sscanf(hex_color, "#%02hhx%02hhx%02hhx%02hhx", &r, &g, &b, &a);
    if(res < 3) {
        r = g = b = a = 255;
    }
    ImColor4 im_color = {
        .x = (float32_t)r / 255,
        .y = (float32_t)g / 255,
        .z = (float32_t)b / 255,
        .w = (float32_t)a / 255,
    };
    return im_color;
}

json_object* sqlite3_column_json_os_dict(sqlite3_stmt* stmt, int32_t col) {
    const char* text = sqlite3_column_text(stmt, col);
    json_object* json = json_tokener_parse(text);
    if(json_object_is_type(json, json_type_object)) {
        return json;
    }
    json_object_put(json);
    json = json_object_new_object();
    if(text != NULL && text[0] != '\0') {
        json_object_object_add(json, "", json_object_new_string(text));
    }
    return json;
}

json_object* db_json_os_dict_get(json_object* json, plat_os_t os) {
    char os_key[4];
    snprintf(os_key, sizeof(os_key), "%d", os);
    json_object* value = json_object_object_get(json, os_key);
    if(value == NULL && os == PLAT_OS) {
        value = json_object_object_get(json, "");
    }
    return value;
}

void db_json_os_dict_add(json_object* json, plat_os_t os, json_object* value) {
    char os_key[4];
    snprintf(os_key, sizeof(os_key), "%d", os);
    json_object_object_add(json, os_key, value);
}

db_value_t db_value_json(json_object* json) {
    const char* text = json_object_to_json_string_ext(
        json,
        JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_NOSLASHESCAPE);
    return (db_value_t){.type = DB_VALUE_TYPE_TEXT, .text = strdup(text)};
}

db_value_t db_value_imcolor4(ImColor4 im_color) {
    char hex_color[10];
    int32_t res = snprintf(
        hex_color,
        sizeof(hex_color),
        "#%02hhx%02hhx%02hhx",
        (uint8_t)(im_color.x * 255),
        (uint8_t)(im_color.y * 255),
        (uint8_t)(im_color.z * 255));
    // Alpha only when it matters, Python reads both forms
    if(res == 7 && im_color.w < 1.0f) {
        res += snprintf(
            &hex_color[res],
            sizeof(hex_color) - res,
            "%02hhx",
            (uint8_t)(im_color.w * 255));
    }
    if(res != 7 && res != 9) {
        snprintf(hex_color, sizeof(hex_color), "%s", "#ffffff");
    }
    return (db_value_t){.type = DB_VALUE_TYPE_TEXT, .text = strdup(hex_color)};
}

static int32_t sqlite3_bind_db_value(sqlite3_stmt* stmt, int32_t param, const db_value_t* value) {
    switch(value->type) {
    case DB_VALUE_TYPE_NULL:
        return sqlite3_bind_null(stmt, param);
    case DB_VALUE_TYPE_INT:
        return sqlite3_bind_int64(stmt, param, value->i);
    case DB_VALUE_TYPE_FLOAT:
        return sqlite3_bind_double(stmt, param, value->f);
    case DB_VALUE_TYPE_TEXT:
        return sqlite3_bind_text(stmt, param, value->text, -1, SQLITE_STATIC);
    }
    return SQLITE_MISUSE;
}

static void db_value_free(db_value_t* value) {
    if(value->type == DB_VALUE_TYPE_TEXT) {
        free(value->text);
    }
}

void db_save_column(
    db_t* db,
    const db_table_t* table,
    size_t column,
    int64_t row_id,
    db_value_t value) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_SAVE_COLUMN,
        .save.column =
            {
                .table = table,
                .index = column,
                .row_id = row_id,
                .value = value,
            },
    };
    db_send_message_async(db, message);
}

static void db_do_save_column(
    db_t* db,
    const db_table_t* table,
    size_t column,
    int64_t row_id,
    const db_value_t* value) {
    const db_column_t* primary_key = NULL;
    for(size_t col = 0; col < table->columns_count; col++) {
        if(table->columns[col].primary_key) {
            primary_key = &table->columns[col];
            break;
        }
    }
    plat_assert(primary_key != NULL);

    int32_t res;
    m_string_t sql;
    m_string_init_printf(
        sql,
        "UPDATE %s SET %s=? WHERE %s=?",
        table->name,
        table->columns[column].name,
        primary_key->name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    PLAT_LOG_T(
        PFX,
        "Saving %s.%s where %s=%lld",
        table->name,
        table->columns[column].name,
        primary_key->name,
        (long long)row_id);
    res = sqlite3_bind_db_value(stmt, 1, value);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_db_value()");

    res = sqlite3_bind_int64(stmt, 2, row_id);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int64()");

    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_DONE, "sqlite3_step()");

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
}

void db_load_settings(db_t* db, settings_t* settings, browser_list_ptr browsers, tab_list_ptr tabs) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_LOAD_SETTINGS,
        .load.settings =
            {
                .ptr = settings,
                .browsers = browsers,
                .tabs = tabs,
            },
    };
    db_send_message_blocking(db, message);
}

void db_load_games(db_t* db, game_ptr_dict_ptr games, label_list_ptr labels, tab_list_ptr tabs) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_LOAD_GAMES,
        .load.games =
            {
                .ptr = games,
                .labels = labels,
                .tabs = tabs,
            },
    };
    db_send_message_blocking(db, message);
}

game_t* db_create_game(db_t* db, game_id_t id) {
    game_t* game;
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_CREATE_GAME,
        .create.game =
            {
                .id = id,
                .out = &game,
            },
    };
    db_send_message_blocking(db, message);
    return game;
}

void db_delete_game(db_t* db, game_id_t id) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_DELETE_GAME,
        .delete.game = id,
    };
    db_send_message_async(db, message);
}

void db_change_game_id(db_t* db, game_id_t old_id, game_id_t new_id) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_CHANGE_GAME_ID,
        .change_game_id = {.old_id = old_id, .new_id = new_id},
    };
    db_send_message_async(db, message);
}

game_timeline_event_ptr db_create_game_timeline_event(
    db_t* db,
    game_t* game,
    game_timeline_event_type_t type,
    m_string_list_ptr arguments) {
    game_timeline_event_ptr timeline_event;
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_CREATE_GAME_TIMELINE_EVENT,
        .create.game_timeline_event =
            {
                .game = game,
                .type = type,
                .arguments = arguments,
                .out = &timeline_event,
            },
    };
    db_send_message_blocking(db, message);
    return timeline_event;
}

void db_load_tabs(db_t* db, tab_list_ptr tabs) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_LOAD_TABS,
        .load.tabs = tabs,
    };
    db_send_message_blocking(db, message);
}

void db_create_tab(db_t* db, tab_ptr tab) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_CREATE_TAB,
        .create.tab = tab,
    };
    db_send_message_blocking(db, message);
}

void db_delete_tab(db_t* db, tab_id_t id) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_DELETE_TAB,
        .delete.tab = id,
    };
    db_send_message_async(db, message);
}

void db_load_labels(db_t* db, label_list_ptr labels) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_LOAD_LABELS,
        .load.labels = labels,
    };
    db_send_message_blocking(db, message);
}

void db_create_label(db_t* db, label_ptr label) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_CREATE_LABEL,
        .create.label = label,
    };
    db_send_message_blocking(db, message);
}

void db_delete_label(db_t* db, label_id_t id) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_DELETE_LABEL,
        .delete.label = id,
    };
    db_send_message_async(db, message);
}

void db_load_cookies(db_t* db, cookie_dict_ptr cookies) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_LOAD_COOKIES,
        .load.cookies = cookies,
    };
    db_send_message_blocking(db, message);
}

void db_save_cookies(db_t* db, cookie_dict_ptr cookies) {
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_SAVE_COOKIES,
        .save.cookies =
            {
                .ptr = cookies,
            },
    };
    db_send_message_blocking(db, message);
}

static bool db_handle_message(db_t* db, db_message_t* message) {
    switch(message->type) {
    case DB_MESSAGE_TYPE_QUIT:
        return true;
    case DB_MESSAGE_TYPE_BACKUP:
        db_do_backup(db);
        break;
    case DB_MESSAGE_TYPE_SET_VERSION:
        db_write_version(db, message->version);
        break;

    case DB_MESSAGE_TYPE_RESET_SETTINGS:
        db_do_reset_settings(db, message->reset_settings.columns, message->reset_settings.count);
        break;

    case DB_MESSAGE_TYPE_SAVE_COLUMN:
        db_do_save_column(
            db,
            message->save.column.table,
            message->save.column.index,
            message->save.column.row_id,
            &message->save.column.value);
        db_value_free(&message->save.column.value);
        break;

    case DB_MESSAGE_TYPE_LOAD_SETTINGS:
        db_do_load_settings(
            db,
            message->load.settings.ptr,
            message->load.settings.browsers,
            message->load.settings.tabs);
        break;

    case DB_MESSAGE_TYPE_LOAD_GAMES:
        db_do_load_games(
            db,
            message->load.games.ptr,
            message->load.games.labels,
            message->load.games.tabs);
        break;
    case DB_MESSAGE_TYPE_CREATE_GAME:
        *message->create.game.out = db_do_create_game(db, message->create.game.id);
        break;
    case DB_MESSAGE_TYPE_DELETE_GAME:
        db_do_delete_game(db, message->delete.game);
        break;
    case DB_MESSAGE_TYPE_CHANGE_GAME_ID:
        db_do_change_game_id(db, message->change_game_id.old_id, message->change_game_id.new_id);
        break;

    case DB_MESSAGE_TYPE_CREATE_GAME_TIMELINE_EVENT:
        *message->create.game_timeline_event.out = db_do_create_game_timeline_event(
            db,
            message->create.game_timeline_event.game,
            message->create.game_timeline_event.type,
            message->create.game_timeline_event.arguments);
        break;

    case DB_MESSAGE_TYPE_LOAD_TABS:
        db_do_load_tabs(db, message->load.tabs);
        break;
    case DB_MESSAGE_TYPE_CREATE_TAB:
        db_do_create_tab(db, message->create.tab);
        break;
    case DB_MESSAGE_TYPE_DELETE_TAB:
        db_do_delete_tab(db, message->delete.tab);
        break;

    case DB_MESSAGE_TYPE_LOAD_LABELS:
        db_do_load_labels(db, message->load.labels);
        break;
    case DB_MESSAGE_TYPE_CREATE_LABEL:
        db_do_create_label(db, message->create.label);
        break;
    case DB_MESSAGE_TYPE_DELETE_LABEL:
        db_do_delete_label(db, message->delete.label);
        break;

    case DB_MESSAGE_TYPE_LOAD_COOKIES:
        db_do_load_cookies(db, message->load.cookies);
        break;
    case DB_MESSAGE_TYPE_SAVE_COOKIES:
        db_do_save_cookies(db, message->save.cookies.ptr);
        break;
    }
    return false;
}

// Backups need a WAL checkpoint and loads can run migrations, neither works inside a transaction
static bool db_message_can_batch(const db_message_t* message) {
    switch(message->type) {
    case DB_MESSAGE_TYPE_SAVE_COLUMN:
    case DB_MESSAGE_TYPE_CREATE_GAME:
    case DB_MESSAGE_TYPE_DELETE_GAME:
    case DB_MESSAGE_TYPE_CHANGE_GAME_ID:
    case DB_MESSAGE_TYPE_CREATE_GAME_TIMELINE_EVENT:
    case DB_MESSAGE_TYPE_CREATE_TAB:
    case DB_MESSAGE_TYPE_DELETE_TAB:
    case DB_MESSAGE_TYPE_CREATE_LABEL:
    case DB_MESSAGE_TYPE_DELETE_LABEL:
    case DB_MESSAGE_TYPE_SAVE_COOKIES:
    case DB_MESSAGE_TYPE_SET_VERSION:
        return true;
    case DB_MESSAGE_TYPE_QUIT:
    case DB_MESSAGE_TYPE_BACKUP:
    case DB_MESSAGE_TYPE_RESET_SETTINGS:
    case DB_MESSAGE_TYPE_LOAD_SETTINGS:
    case DB_MESSAGE_TYPE_LOAD_GAMES:
    case DB_MESSAGE_TYPE_LOAD_TABS:
    case DB_MESSAGE_TYPE_LOAD_LABELS:
    case DB_MESSAGE_TYPE_LOAD_COOKIES:
        return false;
    }
    return false;
}

static void db_exec(db_t* db, const char* sql) {
    int32_t res = sqlite3_exec(db->conn, sql, NULL, NULL, NULL);
    db_assert(db, res, SQLITE_OK, sql);
}

static plat_thread_result_t db_thread(void* ctx) {
    db_t* db = ctx;
    bool quit = false;
    bool in_transaction = false;
    size_t batch_size = 0;
    PLAT_LOG_D(PFX, "Thread started");

    // Writes that queue up while the disk is busy get committed together, so they share one sync
    db_message_t message;
    while(true) {
        if(!db_message_queue_pop_blocking(&message, db->queue, !quit && !in_transaction)) {
            if(!in_transaction) break;
            PLAT_LOG_T(PFX, "Committing batch of %zu messages", batch_size);
            db_exec(db, "COMMIT");
            in_transaction = false;
            continue;
        }

        const bool can_batch = db_message_can_batch(&message);
        if(in_transaction && !can_batch) {
            PLAT_LOG_T(PFX, "Committing batch of %zu messages", batch_size);
            db_exec(db, "COMMIT");
            in_transaction = false;
        } else if(!in_transaction && can_batch) {
            db_exec(db, "BEGIN");
            in_transaction = true;
            batch_size = 0;
        }
        if(in_transaction) {
            batch_size++;
        }

        if(db_handle_message(db, &message)) {
            quit = true;
        }
        if(message.done != NULL) {
            plat_semaphore_give(message.done);
        }
    }

    PLAT_LOG_D(PFX, "Thread stopped");
    return 0;
}

void db_free(db_t* db) {
    PLAT_LOG_D(PFX, "Stopping thread...");
    const db_message_t message = {
        .type = DB_MESSAGE_TYPE_QUIT,
    };
    db_send_message_async(db, message);
    plat_thread_join(db->thread, NULL, PLAT_TIMEOUT_FOREVER);
    db_message_queue_clear(db->queue);

    free((char*)db->name);
    sqlite3_close(db->conn);
    plat_path_free(db->path);
    sqlite3_shutdown();
    free(db);
}
