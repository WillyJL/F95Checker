#include "../_db.h"

DB_TABLE_DEFINE(_GAMES, games, GAMES)

static void db_parse_game(
    db_t* db,
    sqlite3_stmt* stmt,
    game_t* game,
    label_list_ptr labels,
    tab_list_ptr tabs) {
    UNUSED(db);
    size_t col = 0;

    game->id = sqlite3_column_int(stmt, col++);

    bool migrate_custom = sqlite3_column_type(stmt, col) == SQLITE_NULL;
    if(!migrate_custom) {
        game->custom = sqlite3_column_int(stmt, col);
    }
    col++;

    m_string_set(game->name, sqlite3_column_text(stmt, col++));
    m_string_set(game->version, sqlite3_column_text(stmt, col++));
    m_string_set(game->developer, sqlite3_column_text(stmt, col++));
    game->type = sqlite3_column_int(stmt, col++);
    game->status = sqlite3_column_int(stmt, col++);
    m_string_set(game->url, sqlite3_column_text(stmt, col++));
    game->added_on = sqlite3_column_int64(stmt, col++);
    game->last_updated = sqlite3_column_int64(stmt, col++);
    game->last_full_check = sqlite3_column_int64(stmt, col++);
    m_string_set(game->last_check_version, sqlite3_column_text(stmt, col++));
    game->last_launched = sqlite3_column_int64(stmt, col++);
    game->score = sqlite3_column_float(stmt, col++);
    game->votes = sqlite3_column_int(stmt, col++);
    game->rating = sqlite3_column_float(stmt, col++);
    m_string_set(game->finished, sqlite3_column_text(stmt, col++));
    m_string_set(game->installed, sqlite3_column_text(stmt, col++));

    bool migrate_updated = sqlite3_column_type(stmt, col) == SQLITE_NULL;
    if(!migrate_updated) {
        game->updated = sqlite3_column_int(stmt, col);
    }
    col++;

    game->archived = sqlite3_column_int(stmt, col++);

    const char* executables_text = sqlite3_column_text(stmt, col++);
    if(executables_text[0] == '[') {
        json_object* executables_json = json_tokener_parse(executables_text);
        for(size_t i = 0; i < json_object_array_length(executables_json); i++) {
            json_object* executable = json_object_array_get_idx(executables_json, i);
            m_string_set(
                *m_string_list_push_back_new(game->executables),
                json_object_get_string(executable));
        }
        json_object_put(executables_json);
    } else if(executables_text[0] != '\0') {
        m_string_set(*m_string_list_push_back_new(game->executables), executables_text);
    }

    m_string_set(game->description, sqlite3_column_text(stmt, col++));
    m_string_set(game->changelog, sqlite3_column_text(stmt, col++));

    json_object* tags_json = sqlite3_column_json(stmt, col++);
    for(size_t i = 0; i < json_object_array_length(tags_json); i++) {
        json_object* tag = json_object_array_get_idx(tags_json, i);
        int32_t tag_int = json_object_get_int(tag);
        if(tag_int <= 0 || tag_int >= _GAME_TAG_MAX) continue;
        m_bitset_set_at(game->tags, tag_int, true);
    }
    json_object_put(tags_json);

    json_object* unknown_tags_json = sqlite3_column_json(stmt, col++);
    for(size_t i = 0; i < json_object_array_length(unknown_tags_json); i++) {
        json_object* unknown_tag = json_object_array_get_idx(unknown_tags_json, i);
        m_string_t unknown_tag_str;
        m_string_init_set(unknown_tag_str, json_object_get_string(unknown_tag));
        m_string_list_push_back_move(game->unknown_tags, &unknown_tag_str);
    }
    json_object_put(unknown_tags_json);

    game->unknown_tags_flag = sqlite3_column_int(stmt, col++);

    json_object* labels_json = sqlite3_column_json(stmt, col++);
    for(size_t i = 0; i < json_object_array_length(labels_json); i++) {
        json_object* label_id = json_object_array_get_idx(labels_json, i);
        label_id_t label_id_int = json_object_get_int(label_id);
        for each(label_t*, label, label_list_t, labels) {
            if((*label)->id == label_id_int) {
                label_ptr_list_push_back(game->labels, *label);
            }
        }
    }
    json_object_put(labels_json);

    game->tab = NULL;
    if(sqlite3_column_type(stmt, col) != SQLITE_NULL) {
        tab_id_t tab_id = sqlite3_column_int(stmt, col);
        for each(tab_t*, tab, tab_list_t, tabs) {
            if((*tab)->id == tab_id) {
                game->tab = *tab;
                break;
            }
        }
    }
    col++;

    m_string_set(game->notes, sqlite3_column_text(stmt, col++));

    m_string_set(game->image_url, sqlite3_column_text(stmt, col++));
    if(m_string_equal_p(game->image_url, "-")) {
        m_string_set(game->image_url, GAME_IMAGE_URL_MISSING);
    }

    json_object* previews_urls_json = sqlite3_column_json(stmt, col++);
    for(size_t i = 0; i < json_object_array_length(previews_urls_json); i++) {
        json_object* preview_url = json_object_array_get_idx(previews_urls_json, i);
        m_string_t preview_url_str;
        m_string_init_set(preview_url_str, json_object_get_string(preview_url));
        m_string_list_push_back_move(game->previews_urls, &preview_url_str);
    }
    json_object_put(previews_urls_json);

    json_object* downloads_json = sqlite3_column_json(stmt, col++);
    for(size_t i = 0; i < json_object_array_length(downloads_json); i++) {
        json_object* download = json_object_array_get_idx(downloads_json, i);
        game_download_t download_obj;
        game_download_init(download_obj);
        m_string_set(
            download_obj->text,
            json_object_get_string(json_object_array_get_idx(download, 0)));
        json_object* download_links = json_object_array_get_idx(download, 1);
        for(size_t j = 0; j < json_object_array_length(download_links); j++) {
            json_object* download_link = json_object_array_get_idx(download_links, j);
            game_download_link_t download_link_obj;
            game_download_link_init(download_link_obj);
            m_string_set(
                download_link_obj->label,
                json_object_get_string(json_object_array_get_idx(download_link, 0)));
            m_string_set(
                download_link_obj->url,
                json_object_get_string(json_object_array_get_idx(download_link, 1)));
            game_download_link_list_push_back_move(download_obj->links, &download_link_obj);
        }
        game_download_list_push_back_move(game->downloads, &download_obj);
    }
    json_object_put(downloads_json);

    game->reviews_total = sqlite3_column_int(stmt, col++);

    json_object* reviews_json = sqlite3_column_json(stmt, col++);
    for(size_t i = 0; i < json_object_array_length(reviews_json); i++) {
        json_object* review = json_object_array_get_idx(reviews_json, i);
        game_review_t review_obj;
        game_review_init(review_obj);
        m_string_set(
            review_obj->user,
            json_object_get_string(json_object_object_get(review, "user")));
        review_obj->score = json_object_get_double(json_object_object_get(review, "score"));
        m_string_set(
            review_obj->message,
            json_object_get_string(json_object_object_get(review, "message")));
        review_obj->likes = json_object_get_int(json_object_object_get(review, "likes"));
        review_obj->timestamp = json_object_get_int64(json_object_object_get(review, "timestamp"));
        game_review_list_push_back_move(game->reviews, &review_obj);
    }
    json_object_put(reviews_json);

    if(migrate_custom) {
        game->custom = game->status == GAME_STATUS_CUSTOM;
    }
    if(game->id < 0) {
        game->custom = true;
    }

    if(migrate_updated) {
        game->updated = !m_string_empty_p(game->installed) &&
                        !m_string_equal_p(game->installed, game->version);
    }

    if(m_string_equal_p(game->finished, "1") &&
       (!m_string_equal_p(game->installed, "1") && !m_string_equal_p(game->version, "1"))) {
        if(!m_string_empty_p(game->installed)) {
            m_string_set(game->finished, game->installed);
        } else {
            m_string_set(game->finished, game->version);
        }
    }

    if(m_string_equal_p(game->finished, "0") &&
       (!m_string_equal_p(game->installed, "0") && !m_string_equal_p(game->version, "0"))) {
        m_string_reset(game->finished);
    }
}

void db_do_load_games(db_t* db, game_ptr_dict_ptr games, label_list_ptr labels, tab_list_ptr tabs) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    // Create the table and handle schema migrations
    db_create_table(db, &db_games_table);

    // Read all games
    m_string_set(sql, "SELECT ");
    db_append_column_names(sql, &db_games_table);
    m_string_cat_printf(sql, " FROM %s", db_games_table.name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    plat_assert(sqlite3_column_count(stmt) == db_games_table.columns_count);
    while((res = sqlite3_step(stmt)) != SQLITE_DONE) {
        db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
        game_t* game = game_init();
        db_parse_game(db, stmt, game, labels, tabs);
        game_ptr_dict_set_at(games, game->id, game);
    }

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);

    db_do_load_game_timeline_events(db, games);
}

void db_do_save_game(db_t* db, game_t* game, db_games_column_t column) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(
        sql,
        "UPDATE %s SET %s=? WHERE id=?",
        db_games_table.name,
        db_games_table.columns[column].name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    res = sqlite3_bind_int(stmt, 2, game->id);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");

    switch(column) {
    case DB_GAMES_COLUMN_id:
        res = sqlite3_bind_int(stmt, 1, game->id);
        break;
    case DB_GAMES_COLUMN_custom:
        res = sqlite3_bind_int(stmt, 1, game->custom);
        break;
    case DB_GAMES_COLUMN_name:
        res = sqlite3_bind_mstring(stmt, 1, game->name);
        break;
    case DB_GAMES_COLUMN_version:
        res = sqlite3_bind_mstring(stmt, 1, game->version);
        break;
    case DB_GAMES_COLUMN_developer:
        res = sqlite3_bind_mstring(stmt, 1, game->developer);
        break;
    case DB_GAMES_COLUMN_type:
        res = sqlite3_bind_int(stmt, 1, game->type);
        break;
    case DB_GAMES_COLUMN_status:
        res = sqlite3_bind_int(stmt, 1, game->status);
        break;
    case DB_GAMES_COLUMN_url:
        res = sqlite3_bind_mstring(stmt, 1, game->url);
        break;
    case DB_GAMES_COLUMN_added_on:
        res = sqlite3_bind_int64(stmt, 1, game->added_on);
        break;
    case DB_GAMES_COLUMN_last_updated:
        res = sqlite3_bind_int64(stmt, 1, game->last_updated);
        break;
    case DB_GAMES_COLUMN_last_full_check:
        res = sqlite3_bind_int64(stmt, 1, game->last_full_check);
        break;
    case DB_GAMES_COLUMN_last_check_version:
        res = sqlite3_bind_mstring(stmt, 1, game->last_check_version);
        break;
    case DB_GAMES_COLUMN_last_launched:
        res = sqlite3_bind_int64(stmt, 1, game->last_launched);
        break;
    case DB_GAMES_COLUMN_score:
        res = sqlite3_bind_float(stmt, 1, game->score);
        break;
    case DB_GAMES_COLUMN_votes:
        res = sqlite3_bind_int(stmt, 1, game->votes);
        break;
    case DB_GAMES_COLUMN_rating:
        res = sqlite3_bind_float(stmt, 1, game->rating);
        break;
    case DB_GAMES_COLUMN_finished:
        res = sqlite3_bind_mstring(stmt, 1, game->finished);
        break;
    case DB_GAMES_COLUMN_installed:
        res = sqlite3_bind_mstring(stmt, 1, game->installed);
        break;
    case DB_GAMES_COLUMN_updated:
        res = sqlite3_bind_int(stmt, 1, game->updated);
        break;
    case DB_GAMES_COLUMN_archived:
        res = sqlite3_bind_int(stmt, 1, game->archived);
        break;
    case DB_GAMES_COLUMN_executables:
        json_object* executables_json = json_object_new_array();
        for each(m_string_t*, executable, m_string_list_t, game->executables) {
            json_object_array_add(
                executables_json,
                json_object_new_string(m_string_get_cstr(*executable)));
        }
        res = sqlite3_bind_json(stmt, 1, executables_json);
        json_object_put(executables_json);
        break;
    case DB_GAMES_COLUMN_description:
        res = sqlite3_bind_mstring(stmt, 1, game->description);
        break;
    case DB_GAMES_COLUMN_changelog:
        res = sqlite3_bind_mstring(stmt, 1, game->changelog);
        break;
    case DB_GAMES_COLUMN_tags:
        json_object* tags_json = json_object_new_array();
        for(game_tag_t tag = 1; tag < _GAME_TAG_MAX; tag++) {
            if(m_bitset_get(game->tags, tag) == false) continue;
            json_object_array_add(tags_json, json_object_new_int(tag));
        }
        res = sqlite3_bind_json(stmt, 1, tags_json);
        json_object_put(tags_json);
        break;
    case DB_GAMES_COLUMN_unknown_tags:
        json_object* unknown_tags_json = json_object_new_array();
        for each(m_string_t*, unknown_tag, m_string_list_t, game->unknown_tags) {
            json_object_array_add(
                unknown_tags_json,
                json_object_new_string(m_string_get_cstr(*unknown_tag)));
        }
        res = sqlite3_bind_json(stmt, 1, unknown_tags_json);
        json_object_put(unknown_tags_json);
        break;
    case DB_GAMES_COLUMN_unknown_tags_flag:
        res = sqlite3_bind_int(stmt, 1, game->unknown_tags_flag);
        break;
    case DB_GAMES_COLUMN_labels:
        json_object* labels_json = json_object_new_array();
        for each(label_ptr*, label, label_ptr_list_t, game->labels) {
            json_object_array_add(labels_json, json_object_new_int((*label)->id));
        }
        res = sqlite3_bind_json(stmt, 1, labels_json);
        json_object_put(labels_json);
        break;
    case DB_GAMES_COLUMN_tab:
        if(game->tab == NULL) {
            res = sqlite3_bind_null(stmt, 1);
        } else {
            res = sqlite3_bind_int(stmt, 1, game->tab->id);
        }
        break;
    case DB_GAMES_COLUMN_notes:
        res = sqlite3_bind_mstring(stmt, 1, game->notes);
        break;
    case DB_GAMES_COLUMN_image_url:
        res = sqlite3_bind_mstring(stmt, 1, game->image_url);
        break;
    case DB_GAMES_COLUMN_previews_urls:
        json_object* previews_urls_json = json_object_new_array();
        for each(m_string_t*, preview_url, m_string_list_t, game->previews_urls) {
            json_object_array_add(
                previews_urls_json,
                json_object_new_string(m_string_get_cstr(*preview_url)));
        }
        res = sqlite3_bind_json(stmt, 1, previews_urls_json);
        json_object_put(previews_urls_json);
        break;
    case DB_GAMES_COLUMN_downloads:
        json_object* downloads_json = json_object_new_array();
        for each(game_download_t*, download, game_download_list_t, game->downloads) {
            json_object* download_json = json_object_new_array_ext(2);
            json_object_array_put_idx(
                download_json,
                0,
                json_object_new_string(m_string_get_cstr((*download)->text)));
            json_object* download_links_json = json_object_new_array();
            for each(
                game_download_link_t*,
                download_link,
                game_download_link_list_t,
                (*download)->links) {
                json_object* download_link_json = json_object_new_array_ext(2);
                json_object_array_put_idx(
                    download_link_json,
                    0,
                    json_object_new_string(m_string_get_cstr((*download_link)->label)));
                json_object_array_put_idx(
                    download_link_json,
                    1,
                    json_object_new_string(m_string_get_cstr((*download_link)->url)));
                json_object_array_add(download_links_json, download_link_json);
            }
            json_object_array_put_idx(download_json, 1, download_links_json);
            json_object_array_add(downloads_json, download_json);
        }
        res = sqlite3_bind_json(stmt, 1, downloads_json);
        json_object_put(downloads_json);
        break;
    case DB_GAMES_COLUMN_reviews_total:
        res = sqlite3_bind_int(stmt, 1, game->reviews_total);
        break;
    case DB_GAMES_COLUMN_reviews:
        json_object* reviews_json = json_object_new_array();
        for each(game_review_t*, review, game_review_list_t, game->reviews) {
            json_object* review_json = json_object_new_object();
            json_object_object_add(
                review_json,
                "user",
                json_object_new_string(m_string_get_cstr((*review)->user)));
            json_object_object_add(
                review_json,
                "score",
                json_object_new_int((int32_t)(*review)->score));
            json_object_object_add(
                review_json,
                "message",
                json_object_new_string(m_string_get_cstr((*review)->message)));
            json_object_object_add(review_json, "likes", json_object_new_int((*review)->likes));
            json_object_object_add(
                review_json,
                "timestamp",
                json_object_new_int64((*review)->timestamp));
            json_object_array_add(reviews_json, review_json);
        }
        res = sqlite3_bind_json(stmt, 1, reviews_json);
        json_object_put(reviews_json);
        break;
    }
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_*()");

    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_DONE, "sqlite3_step()");

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
}

game_t* db_do_create_game(db_t* db, game_ptr_dict_ptr games, game_id_t id) {
    bool custom = id < 0;
    if(custom) {
        id = -1;
        for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, games) {
            if(pair->key <= id) {
                id = pair->key - 1;
            }
        }
        plat_assert(id < 0);
    }

    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(
        sql,
        "INSERT INTO %s (id,custom,name,added_on) VALUES (?,?,?,?) RETURNING ",
        db_games_table.name);
    db_append_column_names(sql, &db_games_table);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    // id
    res = sqlite3_bind_int(stmt, 1, id);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");

    // custom
    res = sqlite3_bind_int(stmt, 2, custom);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");

    // name
    m_string_t name;
    m_string_init_printf(name, "%s (%d)", custom ? "Custom" : "Unknown", id);
    res = sqlite3_bind_mstring(stmt, 3, name);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_mstring()");
    m_string_clear(name);

    // added_on
    plat_time_spec_t ts = plat_time_get_real();
    res = sqlite3_bind_int64(stmt, 4, ts.tv_sec);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");

    plat_assert(sqlite3_column_count(stmt) == db_games_table.columns_count);
    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_ROW, "sqlite3_step()");

    game_t* game = game_init();
    // New rows have no labels and no tab, so there is nothing to resolve
    db_parse_game(db, stmt, game, NULL, NULL);
    game_ptr_dict_set_at(games, game->id, game);

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
    return game;
}

void db_do_delete_game(db_t* db, game_t* game, game_ptr_dict_ptr games) {
    game_id_t id = game->id;
    bool removed = game_ptr_dict_erase(games, id);
    db_do_delete_game_timeline_events(db, id);
    game_free(game);
    plat_assert(removed);

    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(sql, "DELETE FROM %s WHERE id=?", db_games_table.name);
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
