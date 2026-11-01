#include "../_db.h"

DB_TABLE_DEFINE(_LABELS, labels, LABELS)

static void db_parse_label(db_t* db, sqlite3_stmt* stmt, label_ptr label) {
    UNUSED(db);
    size_t col = 0;

    label->id = sqlite3_column_int(stmt, col++);
    m_string_set(label->name, sqlite3_column_text(stmt, col++));
    label->color = sqlite3_column_imcolor4(stmt, col++);
    label->position = sqlite3_column_int(stmt, col++);
}

void db_do_load_labels(db_t* db, label_list_ptr labels) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    // Create the table and handle schema migrations
    db_create_table(db, &db_labels_table);

    // Read all labels
    m_string_set(sql, "SELECT ");
    db_append_column_names(sql, &db_labels_table);
    m_string_cat_printf(sql, " FROM %s ORDER BY position ASC", db_labels_table.name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    plat_assert(sqlite3_column_count(stmt) == db_labels_table.columns_count);
    while((res = sqlite3_step(stmt)) != SQLITE_DONE) {
        db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
        label_t label;
        label_init(label);
        db_parse_label(db, stmt, label);
        label_list_push_back_move(labels, &label);
    }

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);

    label_list_update_positions(labels, db);
}

void db_do_save_label(db_t* db, label_ptr label, db_labels_column_t column) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(
        sql,
        "UPDATE %s SET %s=? WHERE id=?",
        db_labels_table.name,
        db_labels_table.columns[column].name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    res = sqlite3_bind_int(stmt, 2, label->id);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");

    switch(column) {
    case DB_LABELS_COLUMN_id:
        res = sqlite3_bind_int(stmt, 1, label->id);
        break;
    case DB_LABELS_COLUMN_name:
        res = sqlite3_bind_mstring(stmt, 1, label->name);
        break;
    case DB_LABELS_COLUMN_color:
        res = sqlite3_bind_imcolor4(stmt, 1, label->color);
        break;
    case DB_LABELS_COLUMN_position:
        res = sqlite3_bind_int(stmt, 1, label->position);
        break;
    }
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_*()");

    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_DONE, "sqlite3_step()");

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
}

label_ptr db_do_create_label(db_t* db, label_list_ptr labels) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(sql, "INSERT INTO %s DEFAULT VALUES RETURNING ", db_labels_table.name);
    db_append_column_names(sql, &db_labels_table);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    plat_assert(sqlite3_column_count(stmt) == db_labels_table.columns_count);
    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_ROW, "sqlite3_step()");

    label_t label;
    label_init(label);
    db_parse_label(db, stmt, label);
    label_list_push_back_move(labels, &label);
    label_ptr new_label = *label_list_back(labels);

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);

    label_list_update_positions(labels, db);
    return new_label;
}

void db_do_delete_label(db_t* db, label_ptr label, label_list_ptr labels) {
    label_id_t id = label->id;
    bool removed = false;
    label_list_it_t it;
    for(label_list_it(it, labels); !label_list_end_p(it); label_list_next(it)) {
        if(*label_list_cref(it) == label) {
            label_list_remove(labels, it);
            removed = true;
            break;
        }
    }
    plat_assert(removed);

    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(sql, "DELETE FROM %s WHERE id=?", db_labels_table.name);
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

    label_list_update_positions(labels, db);
}
