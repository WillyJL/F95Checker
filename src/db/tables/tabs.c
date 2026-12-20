#include "../_db.h"

DB_TABLE_DEFINE(_TABS, tabs, TABS)

static void db_parse_tab(db_t* db, sqlite3_stmt* stmt, tab_ptr tab) {
    UNUSED(db);
    size_t col = 0;

    tab->id = sqlite3_column_int(stmt, col++);
    // Python left the default name empty and only showed it as the default
    m_string_set(tab->name, sqlite3_column_text(stmt, col++));
    if(m_string_empty_p(tab->name)) {
        m_string_set(tab->name, TAB_DEF_NAME);
    }
    m_string_set(tab->icon, sqlite3_column_text(stmt, col++));

    if(sqlite3_column_type(stmt, col) == SQLITE_NULL) {
        tab->color = (ImColor4){0, 0, 0, 0};
    } else {
        tab->color = sqlite3_column_imcolor4(stmt, col);
    }
    col++;

    tab->position = sqlite3_column_int(stmt, col++);
}

void db_do_load_tabs(db_t* db, tab_list_ptr tabs) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    // Create the table and handle schema migrations
    db_create_table(db, &db_tabs_table);

    // Read all tabs
    m_string_set(sql, "SELECT ");
    db_append_column_names(sql, &db_tabs_table);
    m_string_cat_printf(sql, " FROM %s ORDER BY position ASC", db_tabs_table.name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    plat_assert(sqlite3_column_count(stmt) == db_tabs_table.columns_count);
    while((res = sqlite3_step(stmt)) != SQLITE_DONE) {
        db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
        tab_t tab;
        tab_init(tab);
        db_parse_tab(db, stmt, tab);
        PLAT_LOG_T(PFX, "Loaded tab %d '%s'", tab->id, m_string_get_cstr(tab->name));
        tab_list_push_back_move(tabs, &tab);
    }
    PLAT_LOG_D(PFX, "Loaded %zu tabs", tab_list_size(tabs));

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
}

void db_save_tab(db_t* db, tab_ptr tab, db_tabs_column_t column) {
    db_value_t value;
    switch(column) {
    case DB_TABS_COLUMN_id:
        value = db_value_int(tab->id);
        break;
    case DB_TABS_COLUMN_name:
        value = db_value_mstring(tab->name);
        break;
    case DB_TABS_COLUMN_icon:
        value = db_value_mstring(tab->icon);
        break;
    case DB_TABS_COLUMN_color:
        if(tab->color.w == 0) {
            value = db_value_null();
        } else {
            value = db_value_imcolor4(tab->color);
        }
        break;
    case DB_TABS_COLUMN_position:
        value = db_value_int(tab->position);
        break;
    }
    db_save_column(db, &db_tabs_table, column, tab->id, value);
}

void db_do_create_tab(db_t* db, tab_ptr tab) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(sql, "INSERT INTO %s DEFAULT VALUES RETURNING ", db_tabs_table.name);
    db_append_column_names(sql, &db_tabs_table);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    plat_assert(sqlite3_column_count(stmt) == db_tabs_table.columns_count);
    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_ROW, "sqlite3_step()");

    db_parse_tab(db, stmt, tab);

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
}

void db_do_delete_tab(db_t* db, tab_id_t id) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(sql, "DELETE FROM %s WHERE id=?", db_tabs_table.name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    res = sqlite3_bind_int(stmt, 1, id);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");

    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_DONE, "sqlite3_step()");

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
}
