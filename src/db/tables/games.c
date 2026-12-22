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
    // Like Python, ids this version doesn't know become unknown
    const int32_t type = sqlite3_column_int(stmt, col++);
    game->type = game_type_is_valid(type) ? type : GAME_TYPE_UNKNOWN;
    const int32_t status = sqlite3_column_int(stmt, col++);
    game->status = status > 0 && status < _GAME_STATUS_MAX ? status : GAME_STATUS_UNKNOWN;
    m_string_set(game->url, sqlite3_column_text(stmt, col++));
    game->added_on = sqlite3_column_int64(stmt, col++);
    game->last_updated = sqlite3_column_int64(stmt, col++);
    game->last_full_check = sqlite3_column_int64(stmt, col++);
    m_string_set(game->last_check_version, sqlite3_column_text(stmt, col++));
    game->last_launched = sqlite3_column_int64(stmt, col++);
    game->playtime = sqlite3_column_double(stmt, col++);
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

    json_object* launch_wrapper_json = sqlite3_column_json_os_dict(stmt, col++);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        json_object* launch_wrapper = db_json_os_dict_get(launch_wrapper_json, os);
        if(!json_object_is_type(launch_wrapper, json_type_string)) continue;
        m_string_set(game->launch_wrapper[os], json_object_get_string(launch_wrapper));
    }
    json_object_put(launch_wrapper_json);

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

    // Labels are kept in position order, and the labels list already is
    json_object* labels_json = sqlite3_column_json(stmt, col++);
    const size_t labels_count = json_object_array_length(labels_json);
    if(labels_count > 0) {
        for each(label_t*, label, label_list_t, labels) {
            for(size_t i = 0; i < labels_count; i++) {
                json_object* label_id = json_object_array_get_idx(labels_json, i);
                if((*label)->id == json_object_get_int(label_id)) {
                    label_ptr_list_push_back(game->labels, *label);
                    break;
                }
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

    // Finished used to be a bool, Python migrated it to "True"/"False" but here it stays "1"/"0"
    const char* finished_true = NULL;
    const char* finished_false = NULL;
    if(m_string_equal_p(game->finished, "True") || m_string_equal_p(game->finished, "1")) {
        finished_true = m_string_get_cstr(game->finished);
    } else if(m_string_equal_p(game->finished, "False") || m_string_equal_p(game->finished, "0")) {
        finished_false = m_string_get_cstr(game->finished);
    }
    if(finished_true != NULL && !m_string_equal_p(game->installed, finished_true) &&
       !m_string_equal_p(game->version, finished_true)) {
        if(!m_string_empty_p(game->installed)) {
            m_string_set(game->finished, game->installed);
        } else {
            m_string_set(game->finished, game->version);
        }
    } else if(
        finished_false != NULL && !m_string_equal_p(game->installed, finished_false) &&
        !m_string_equal_p(game->version, finished_false)) {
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
        PLAT_LOG_T(PFX, "Loaded game %d '%s'", game->id, m_string_get_cstr(game->name));
        game_ptr_dict_set_at(games, game->id, game);
    }
    PLAT_LOG_D(PFX, "Loaded %zu games", game_ptr_dict_size(games));

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);

    db_do_load_game_timeline_events(db, games);
}

void db_save_game(db_t* db, game_t* game, db_games_column_t column) {
    db_value_t value;
    switch(column) {
    case DB_GAMES_COLUMN_id:
        value = db_value_int(game->id);
        break;
    case DB_GAMES_COLUMN_custom:
        value = db_value_int(game->custom);
        break;
    case DB_GAMES_COLUMN_name:
        value = db_value_mstring(game->name);
        break;
    case DB_GAMES_COLUMN_version:
        value = db_value_mstring(game->version);
        break;
    case DB_GAMES_COLUMN_developer:
        value = db_value_mstring(game->developer);
        break;
    case DB_GAMES_COLUMN_type:
        value = db_value_int(game->type);
        break;
    case DB_GAMES_COLUMN_status:
        value = db_value_int(game->status);
        break;
    case DB_GAMES_COLUMN_url:
        value = db_value_mstring(game->url);
        break;
    case DB_GAMES_COLUMN_added_on:
        value = db_value_int(game->added_on);
        break;
    case DB_GAMES_COLUMN_last_updated:
        value = db_value_int(game->last_updated);
        break;
    case DB_GAMES_COLUMN_last_full_check:
        value = db_value_int(game->last_full_check);
        break;
    case DB_GAMES_COLUMN_last_check_version:
        value = db_value_mstring(game->last_check_version);
        break;
    case DB_GAMES_COLUMN_last_launched:
        value = db_value_int(game->last_launched);
        break;
    case DB_GAMES_COLUMN_playtime:
        value = db_value_float(game->playtime);
        break;
    case DB_GAMES_COLUMN_score:
        value = db_value_float(game->score);
        break;
    case DB_GAMES_COLUMN_votes:
        value = db_value_int(game->votes);
        break;
    case DB_GAMES_COLUMN_rating:
        value = db_value_float(game->rating);
        break;
    case DB_GAMES_COLUMN_finished:
        value = db_value_mstring(game->finished);
        break;
    case DB_GAMES_COLUMN_installed:
        value = db_value_mstring(game->installed);
        break;
    case DB_GAMES_COLUMN_updated:
        value = db_value_int(game->updated);
        break;
    case DB_GAMES_COLUMN_archived:
        value = db_value_int(game->archived);
        break;
    case DB_GAMES_COLUMN_executables:
        json_object* executables_json = json_object_new_array();
        for each(m_string_t*, executable, m_string_list_t, game->executables) {
            json_object_array_add(
                executables_json,
                json_object_new_string(m_string_get_cstr(*executable)));
        }
        value = db_value_json(executables_json);
        json_object_put(executables_json);
        break;
    case DB_GAMES_COLUMN_launch_wrapper:
        json_object* launch_wrapper_json = json_object_new_object();
        for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
            if(m_string_empty_p(game->launch_wrapper[os])) continue;
            db_json_os_dict_add(
                launch_wrapper_json,
                os,
                json_object_new_string(m_string_get_cstr(game->launch_wrapper[os])));
        }
        value = db_value_json(launch_wrapper_json);
        json_object_put(launch_wrapper_json);
        break;
    case DB_GAMES_COLUMN_description:
        value = db_value_mstring(game->description);
        break;
    case DB_GAMES_COLUMN_changelog:
        value = db_value_mstring(game->changelog);
        break;
    case DB_GAMES_COLUMN_tags:
        json_object* tags_json = json_object_new_array();
        for(game_tag_t tag = 1; tag < _GAME_TAG_MAX; tag++) {
            if(m_bitset_get(game->tags, tag) == false) continue;
            json_object_array_add(tags_json, json_object_new_int(tag));
        }
        value = db_value_json(tags_json);
        json_object_put(tags_json);
        break;
    case DB_GAMES_COLUMN_unknown_tags:
        json_object* unknown_tags_json = json_object_new_array();
        for each(m_string_t*, unknown_tag, m_string_list_t, game->unknown_tags) {
            json_object_array_add(
                unknown_tags_json,
                json_object_new_string(m_string_get_cstr(*unknown_tag)));
        }
        value = db_value_json(unknown_tags_json);
        json_object_put(unknown_tags_json);
        break;
    case DB_GAMES_COLUMN_unknown_tags_flag:
        value = db_value_int(game->unknown_tags_flag);
        break;
    case DB_GAMES_COLUMN_labels:
        json_object* labels_json = json_object_new_array();
        for each(label_ptr*, label, label_ptr_list_t, game->labels) {
            json_object_array_add(labels_json, json_object_new_int((*label)->id));
        }
        value = db_value_json(labels_json);
        json_object_put(labels_json);
        break;
    case DB_GAMES_COLUMN_tab:
        if(game->tab == NULL) {
            value = db_value_null();
        } else {
            value = db_value_int(game->tab->id);
        }
        break;
    case DB_GAMES_COLUMN_notes:
        value = db_value_mstring(game->notes);
        break;
    case DB_GAMES_COLUMN_image_url:
        value = db_value_mstring(game->image_url);
        break;
    case DB_GAMES_COLUMN_previews_urls:
        json_object* previews_urls_json = json_object_new_array();
        for each(m_string_t*, preview_url, m_string_list_t, game->previews_urls) {
            json_object_array_add(
                previews_urls_json,
                json_object_new_string(m_string_get_cstr(*preview_url)));
        }
        value = db_value_json(previews_urls_json);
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
        value = db_value_json(downloads_json);
        json_object_put(downloads_json);
        break;
    case DB_GAMES_COLUMN_reviews_total:
        value = db_value_int(game->reviews_total);
        break;
    case DB_GAMES_COLUMN_reviews:
        json_object* reviews_json = json_object_new_array();
        for each(game_review_t*, review, game_review_list_t, game->reviews) {
            json_object* review_json = json_object_new_object();
            json_object_object_add(
                review_json,
                "user",
                json_object_new_string(m_string_get_cstr((*review)->user)));
            json_object_object_add(review_json, "score", json_object_new_double((*review)->score));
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
        value = db_value_json(reviews_json);
        json_object_put(reviews_json);
        break;
    }
    db_save_column(db, &db_games_table, column, game->id, value);
}

game_t* db_do_create_game(db_t* db, game_id_t id) {
    const bool custom = id < 0;

    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    m_string_printf(
        sql,
        "INSERT INTO %s (id,custom,name,url,added_on,last_updated) VALUES (?,?,?,?,?,?) "
        "RETURNING ",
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
    m_string_t str;
    m_string_init_printf(str, "%s (%d)", custom ? "Custom game" : "Unknown", id);
    res = sqlite3_bind_mstring(stmt, 3, str);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_mstring()");

    // url
    if(custom) {
        m_string_reset(str);
    } else {
        m_string_printf(str, "%s%d", GAME_THREAD_URL, id);
    }
    res = sqlite3_bind_mstring(stmt, 4, str);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_mstring()");
    m_string_clear(str);

    // added_on
    plat_time_spec_t ts = plat_time_get_real();
    res = sqlite3_bind_int64(stmt, 5, ts.tv_sec);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int64()");

    // last_updated, custom games have nothing to check it against
    res = sqlite3_bind_int64(stmt, 6, custom ? datestamp_from_timestamp(ts.tv_sec) : 0);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int64()");

    plat_assert(sqlite3_column_count(stmt) == db_games_table.columns_count);
    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_ROW, "sqlite3_step()");

    game_t* game = game_init();
    // New rows have no labels and no tab, so there is nothing to resolve
    db_parse_game(db, stmt, game, NULL, NULL);

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
    return game;
}

void db_do_delete_game(db_t* db, game_id_t id) {
    db_do_delete_game_timeline_events(db, id);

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

void db_do_change_game_id(db_t* db, game_id_t old_id, game_id_t new_id) {
    int32_t res;
    m_string_t sql;
    m_string_init_printf(sql, "UPDATE %s SET id=? WHERE id=?", db_games_table.name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    res = sqlite3_bind_int(stmt, 1, new_id);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");
    res = sqlite3_bind_int(stmt, 2, old_id);
    db_assert(db, res, SQLITE_OK, "sqlite3_bind_int()");

    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_DONE, "sqlite3_step()");

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");
    m_string_clear(sql);

    db_do_move_game_timeline_events(db, old_id, new_id);
}
