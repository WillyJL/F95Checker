#include "../_db.h"

DB_TABLE_DEFINE(_SETTINGS, settings, SETTINGS)

static void db_parse_os_paths(sqlite3_stmt* stmt, int32_t col, plat_path_t* paths[_PLAT_OS_MAX]) {
    json_object* json = sqlite3_column_json_os_dict(stmt, col);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        json_object* path = db_json_os_dict_get(json, os);
        if(!json_object_is_type(path, json_type_string)) continue;
        plat_path_set(paths[os], json_object_get_string(path));
    }
    json_object_put(json);
}

static db_value_t db_value_os_paths(plat_path_t* paths[_PLAT_OS_MAX]) {
    json_object* json = json_object_new_object();
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        if(plat_path_is_empty(paths[os])) continue;
        db_json_os_dict_add(json, os, json_object_new_string(plat_path_cstr(paths[os])));
    }
    db_value_t value = db_value_json(json);
    json_object_put(json);
    return value;
}

static anim_compress_t db_parse_anim_compress(int32_t value) {
    return value >= ANIM_COMPRESS_DISABLED && value <= ANIM_COMPRESS_TEXTURE ? value :
                                                                               ANIM_COMPRESS_AV1;
}

static void db_parse_settings(
    db_t* db,
    sqlite3_stmt* stmt,
    settings_t* settings,
    browser_list_ptr browsers,
    tab_list_ptr tabs) {
    UNUSED(db);
    size_t col = 1; // Skip _ column

    settings->anim_compress_covers = db_parse_anim_compress(sqlite3_column_int(stmt, col++));
    settings->anim_compress_previews = db_parse_anim_compress(sqlite3_column_int(stmt, col++));
    settings->app_beta_updates = sqlite3_column_int(stmt, col++);
    settings->background_on_close = sqlite3_column_int(stmt, col++);
    settings->bg_notifs_interval = sqlite3_column_int(stmt, col++);
    settings->bg_refresh_interval = sqlite3_column_int(stmt, col++);
    m_string_set(settings->browser_custom_arguments, sqlite3_column_text(stmt, col++));
    m_string_set(settings->browser_custom_executable, sqlite3_column_text(stmt, col++));
    settings->browser_html = sqlite3_column_int(stmt, col++);
    settings->browser_private = sqlite3_column_int(stmt, col++);

    settings->browser = *browser_list_front(browsers); // Integrated by default
    browser_hash_t browser_hash = sqlite3_column_int64(stmt, col);
    for each(browser_t*, browser, browser_list_t, browsers) {
        if((*browser)->hash == browser_hash) {
            settings->browser = *browser;
            break;
        }
    }
    col++;

    settings->cell_image_ratio = sqlite3_column_float(stmt, col++);
    settings->check_notifs = sqlite3_column_int(stmt, col++);
    settings->compact_timeline = sqlite3_column_int(stmt, col++);
    settings->confirm_on_remove = sqlite3_column_int(stmt, col++);
    settings->copy_urls_as_bbcode = sqlite3_column_int(stmt, col++);
    m_string_set(settings->datestamp_format, sqlite3_column_text(stmt, col++));

    db_parse_os_paths(stmt, col++, settings->default_exe_dir);

    json_object* default_launch_wrapper_json = sqlite3_column_json_os_dict(stmt, col++);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        json_object* os_json = db_json_os_dict_get(default_launch_wrapper_json, os);
        for(game_type_t type = 1; type < _GAME_TYPE_MAX; type++) {
            char type_key[4];
            snprintf(type_key, sizeof(type_key), "%d", type);
            json_object* wrapper = json_object_object_get(os_json, type_key);
            if(!json_object_is_type(wrapper, json_type_string)) continue;
            m_string_set(
                settings->default_launch_wrapper[os][type],
                json_object_get_string(wrapper));
        }
    }
    json_object_put(default_launch_wrapper_json);

    settings->default_tab_is_new = sqlite3_column_int(stmt, col++);
    const int32_t display_mode = sqlite3_column_int(stmt, col++);
    settings->display_mode = display_mode >= DISPLAY_MODE_LIST &&
                                     display_mode <= DISPLAY_MODE_KANBAN ?
                                 display_mode :
                                 DISPLAY_MODE_LIST;

    settings->display_tab = NULL;
    if(sqlite3_column_type(stmt, col) != SQLITE_NULL) {
        tab_id_t tab_id = sqlite3_column_int(stmt, col);
        for each(tab_t*, tab, tab_list_t, tabs) {
            if((*tab)->id == tab_id) {
                settings->display_tab = *tab;
                break;
            }
        }
    }
    col++;

    db_parse_os_paths(stmt, col++, settings->downloads_dir);
    settings->downloads_extract = sqlite3_column_int(stmt, col++);

    settings->ext_background_add = sqlite3_column_int(stmt, col++);
    settings->ext_highlight_tags = sqlite3_column_int(stmt, col++);
    settings->ext_icon_glow = sqlite3_column_int(stmt, col++);
    settings->filter_all_tabs = sqlite3_column_int(stmt, col++);
    settings->fit_images = sqlite3_column_int(stmt, col++);
    m_string_set(settings->github_token, sqlite3_column_text(stmt, col++));
    settings->grid_columns = sqlite3_column_int(stmt, col++);

    json_object* hidden_timeline_events_json = sqlite3_column_json(stmt, col++);
    memset(settings->hidden_timeline_events, false, sizeof(settings->hidden_timeline_events));
    for(size_t i = 0; i < json_object_array_length(hidden_timeline_events_json); i++) {
        json_object* timeline_event = json_object_array_get_idx(hidden_timeline_events_json, i);
        int32_t timeline_event_int = json_object_get_int(timeline_event);
        if(timeline_event_int <= 0 || timeline_event_int >= _GAME_TIMELINE_EVENT_MAX) continue;
        settings->hidden_timeline_events[timeline_event_int] = true;
    }
    json_object_put(hidden_timeline_events_json);

    settings->hide_empty_tabs = sqlite3_column_int(stmt, col++);
    settings->highlight_tags = sqlite3_column_int(stmt, col++);
    settings->ignore_semaphore_timeouts = sqlite3_column_int(stmt, col++);
    settings->image_io_threads = sqlite3_column_int(stmt, col++);
    settings->image_decode_threads = sqlite3_column_int(stmt, col++);
    settings->image_decode_gif_max = sqlite3_column_int(stmt, col++);
    settings->independent_tab_views = sqlite3_column_int(stmt, col++);
    settings->insecure_ssl = sqlite3_column_int(stmt, col++);
    settings->interface_scaling = sqlite3_column_float(stmt, col++);
    settings->last_successful_refresh = sqlite3_column_int64(stmt, col++);

    json_object* manual_sort_list_json = sqlite3_column_json(stmt, col++);
    game_id_array_resize(
        settings->_manual_sort_list_temp,
        json_object_array_length(manual_sort_list_json));
    for(size_t i = 0; i < json_object_array_length(manual_sort_list_json); i++) {
        json_object* manual_sort_id = json_object_array_get_idx(manual_sort_list_json, i);
        game_id_array_set_at(
            settings->_manual_sort_list_temp,
            i,
            json_object_get_int(manual_sort_id));
    }
    json_object_put(manual_sort_list_json);

    settings->mark_installed_after_add = sqlite3_column_int(stmt, col++);
    settings->max_connections = sqlite3_column_int(stmt, col++);
    settings->max_retries = sqlite3_column_int(stmt, col++);
    settings->notifs_show_update_banner = sqlite3_column_int(stmt, col++);
    settings->play_gifs = sqlite3_column_int(stmt, col++);
    settings->play_gifs_unfocused = sqlite3_column_int(stmt, col++);
    settings->preload_nearby_images = sqlite3_column_int(stmt, col++);
    settings->previews_enabled = sqlite3_column_int(stmt, col++);
    settings->previews_height = sqlite3_column_int(stmt, col++);
    const int32_t proxy_type = sqlite3_column_int(stmt, col++);
    settings->proxy_type = proxy_type >= PROXY_TYPE_DISABLED && proxy_type <= PROXY_TYPE_HTTP ?
                               proxy_type :
                               PROXY_TYPE_DISABLED;
    m_string_set(settings->proxy_host, sqlite3_column_text(stmt, col++));
    settings->proxy_port = sqlite3_column_int(stmt, col++);
    m_string_set(settings->proxy_username, sqlite3_column_text(stmt, col++));
    m_string_set(settings->proxy_password, sqlite3_column_text(stmt, col++));
    settings->quick_filters = sqlite3_column_int(stmt, col++);
    settings->refresh_archived_games = sqlite3_column_int(stmt, col++);
    settings->refresh_completed_games = sqlite3_column_int(stmt, col++);
    settings->request_timeout = sqlite3_column_int(stmt, col++);
    settings->rpc_enabled = sqlite3_column_int(stmt, col++);
    m_string_set(settings->rpdl_password, sqlite3_column_text(stmt, col++));
    m_string_set(settings->rpdl_token, sqlite3_column_text(stmt, col++));
    m_string_set(settings->rpdl_username, sqlite3_column_text(stmt, col++));
    settings->scroll_amount = sqlite3_column_float(stmt, col++);
    settings->scroll_smooth = sqlite3_column_int(stmt, col++);
    settings->scroll_smooth_speed = sqlite3_column_float(stmt, col++);
    settings->select_executable_after_add = sqlite3_column_int(stmt, col++);
    settings->show_remove_btn = sqlite3_column_int(stmt, col++);
    settings->software_webview = sqlite3_column_int(stmt, col++);
    settings->start_in_background = sqlite3_column_int(stmt, col++);
    settings->start_refresh = sqlite3_column_int(stmt, col++);
    settings->style_accent = sqlite3_column_imcolor4(stmt, col++);
    settings->style_alt_bg = sqlite3_column_imcolor4(stmt, col++);
    settings->style_bg = sqlite3_column_imcolor4(stmt, col++);
    settings->style_border = sqlite3_column_imcolor4(stmt, col++);
    settings->style_corner_radius = sqlite3_column_int(stmt, col++);
    settings->style_text = sqlite3_column_imcolor4(stmt, col++);
    settings->style_text_dim = sqlite3_column_imcolor4(stmt, col++);
    settings->table_header_outside_list = sqlite3_column_int(stmt, col++);

    json_object* tags_highlights_json = sqlite3_column_json(stmt, col++);
    for(game_tag_t tag = 1; tag < _GAME_TAG_MAX; tag++) {
        char tag_key[8];
        snprintf(tag_key, sizeof(tag_key), "%d", tag);
        json_object* tag_highlight = json_object_object_get(tags_highlights_json, tag_key);
        const int32_t tag_highlight_int = json_object_get_int(tag_highlight);
        if(!json_object_is_type(tag_highlight, json_type_int) ||
           tag_highlight_int < TAG_HIGHLIGHT_POSITIVE ||
           tag_highlight_int > TAG_HIGHLIGHT_CRITICAL) {
            settings->tags_highlights[tag] = TAG_HIGHLIGHT_NONE;
        } else {
            settings->tags_highlights[tag] = tag_highlight_int;
        }
    }
    json_object_put(tags_highlights_json);

    const int32_t tex_compress = sqlite3_column_int(stmt, col++);
    settings->tex_compress = tex_compress >= TEX_COMPRESS_DISABLED &&
                                     tex_compress <= TEX_COMPRESS_BC7 ?
                                 tex_compress :
                                 TEX_COMPRESS_DISABLED;
    settings->tex_compress_covers = sqlite3_column_int(stmt, col++);
    settings->tex_compress_previews = sqlite3_column_int(stmt, col++);
    settings->tex_compress_replace = sqlite3_column_int(stmt, col++);
    m_string_set(settings->timestamp_format, sqlite3_column_text(stmt, col++));
    settings->unload_offscreen_images = sqlite3_column_int(stmt, col++);
    settings->vsync = sqlite3_column_int(stmt, col++);
    settings->weighted_score = sqlite3_column_int(stmt, col++);

    json_object* wine_extra_runners_dirs_json = sqlite3_column_json_os_dict(stmt, col++);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        json_object* dirs_json = db_json_os_dict_get(wine_extra_runners_dirs_json, os);
        if(!json_object_is_type(dirs_json, json_type_array)) continue;
        for(size_t i = 0; i < json_object_array_length(dirs_json); i++) {
            json_object* dir = json_object_array_get_idx(dirs_json, i);
            if(!json_object_is_type(dir, json_type_string)) continue;
            m_string_set(
                *m_string_list_push_back_new(settings->wine_extra_runners_dirs[os]),
                json_object_get_string(dir));
        }
    }
    json_object_put(wine_extra_runners_dirs_json);

    db_parse_os_paths(stmt, col++, settings->wine_prefixes_dir);
    settings->zoom_area = sqlite3_column_int(stmt, col++);
    settings->zoom_enabled = sqlite3_column_int(stmt, col++);
    settings->zoom_times = sqlite3_column_float(stmt, col++);
}

void db_do_reset_settings(db_t* db, const db_settings_column_t* columns, size_t count) {
    // Columns added for the C version need to exist first
    db_create_table(db, &db_settings_table);
    db_migration_prelude(db, "Resetting %zu settings to their defaults", count);
    m_string_t sql;
    m_string_init_printf(sql, "UPDATE %s SET ", db_settings_table.name);
    for(size_t i = 0; i < count; i++) {
        const db_column_t* column = &db_settings_table.columns[columns[i]];
        plat_assert(column->def != NULL);
        m_string_cat_printf(sql, "%s = %s,", column->name, column->def);
    }
    m_string_strim(sql, ",");
    const int32_t res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_exec()");
    m_string_clear(sql);
}

void db_do_load_settings(
    db_t* db,
    settings_t* settings,
    browser_list_ptr browsers,
    tab_list_ptr tabs) {
    int32_t res;
    m_string_t sql;
    m_string_init(sql);

    // Create the table and handle schema migrations
    db_create_table(db, &db_settings_table);

    // Insert the main settings row
    m_string_printf(
        sql,
        "INSERT INTO %s (_) VALUES (0) ON CONFLICT DO NOTHING",
        db_settings_table.name);
    res = sqlite3_exec(db->conn, m_string_get_cstr(sql), NULL, NULL, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_exec()");

    // Read the main settings row
    m_string_set(sql, "SELECT ");
    db_append_column_names(sql, &db_settings_table);
    m_string_cat_printf(sql, " FROM %s", db_settings_table.name);
    sqlite3_stmt* stmt;
    res = sqlite3_prepare_v2(db->conn, m_string_get_cstr(sql), -1, &stmt, NULL);
    db_assert(db, res, SQLITE_OK, "sqlite3_prepare_v2()");

    plat_assert(sqlite3_column_count(stmt) == db_settings_table.columns_count);
    res = sqlite3_step(stmt);
    db_assert(db, res, SQLITE_ROW, "sqlite3_step()");
    db_parse_settings(db, stmt, settings, browsers, tabs);
    PLAT_LOG_D(PFX, "Loaded settings");

    res = sqlite3_finalize(stmt);
    db_assert(db, res, SQLITE_OK, "sqlite3_finalize()");

    m_string_clear(sql);
}

void db_save_setting(db_t* db, settings_t* settings, db_settings_column_t column) {
    db_value_t value;
    switch(column) {
    case DB_SETTINGS_COLUMN__:
        value = db_value_int(0);
        break;
    case DB_SETTINGS_COLUMN_anim_compress_covers:
        value = db_value_int(settings->anim_compress_covers);
        break;
    case DB_SETTINGS_COLUMN_anim_compress_previews:
        value = db_value_int(settings->anim_compress_previews);
        break;
    case DB_SETTINGS_COLUMN_app_beta_updates:
        value = db_value_int(settings->app_beta_updates);
        break;
    case DB_SETTINGS_COLUMN_background_on_close:
        value = db_value_int(settings->background_on_close);
        break;
    case DB_SETTINGS_COLUMN_bg_notifs_interval:
        value = db_value_int(settings->bg_notifs_interval);
        break;
    case DB_SETTINGS_COLUMN_bg_refresh_interval:
        value = db_value_int(settings->bg_refresh_interval);
        break;
    case DB_SETTINGS_COLUMN_browser_custom_arguments:
        value = db_value_mstring(settings->browser_custom_arguments);
        break;
    case DB_SETTINGS_COLUMN_browser_custom_executable:
        value = db_value_mstring(settings->browser_custom_executable);
        break;
    case DB_SETTINGS_COLUMN_browser_html:
        value = db_value_int(settings->browser_html);
        break;
    case DB_SETTINGS_COLUMN_browser_private:
        value = db_value_int(settings->browser_private);
        break;
    case DB_SETTINGS_COLUMN_browser:
        value = db_value_int(settings->browser->hash);
        break;
    case DB_SETTINGS_COLUMN_cell_image_ratio:
        value = db_value_float(settings->cell_image_ratio);
        break;
    case DB_SETTINGS_COLUMN_check_notifs:
        value = db_value_int(settings->check_notifs);
        break;
    case DB_SETTINGS_COLUMN_compact_timeline:
        value = db_value_int(settings->compact_timeline);
        break;
    case DB_SETTINGS_COLUMN_confirm_on_remove:
        value = db_value_int(settings->confirm_on_remove);
        break;
    case DB_SETTINGS_COLUMN_copy_urls_as_bbcode:
        value = db_value_int(settings->copy_urls_as_bbcode);
        break;
    case DB_SETTINGS_COLUMN_datestamp_format:
        value = db_value_mstring(settings->datestamp_format);
        break;
    case DB_SETTINGS_COLUMN_default_exe_dir:
        value = db_value_os_paths(settings->default_exe_dir);
        break;
    case DB_SETTINGS_COLUMN_default_launch_wrapper:
        json_object* default_launch_wrapper_json = json_object_new_object();
        for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
            json_object* os_json = json_object_new_object();
            for(game_type_t type = 1; type < _GAME_TYPE_MAX; type++) {
                if(m_string_empty_p(settings->default_launch_wrapper[os][type])) continue;
                char type_key[4];
                snprintf(type_key, sizeof(type_key), "%d", type);
                json_object_object_add(
                    os_json,
                    type_key,
                    json_object_new_string(
                        m_string_get_cstr(settings->default_launch_wrapper[os][type])));
            }
            if(json_object_object_length(os_json) == 0) {
                json_object_put(os_json);
                continue;
            }
            db_json_os_dict_add(default_launch_wrapper_json, os, os_json);
        }
        value = db_value_json(default_launch_wrapper_json);
        json_object_put(default_launch_wrapper_json);
        break;
    case DB_SETTINGS_COLUMN_default_tab_is_new:
        value = db_value_int(settings->default_tab_is_new);
        break;
    case DB_SETTINGS_COLUMN_display_mode:
        value = db_value_int(settings->display_mode);
        break;
    case DB_SETTINGS_COLUMN_display_tab:
        if(settings->display_tab == NULL) {
            value = db_value_null();
        } else {
            value = db_value_int(settings->display_tab->id);
        }
        break;
    case DB_SETTINGS_COLUMN_downloads_dir:
        value = db_value_os_paths(settings->downloads_dir);
        break;
    case DB_SETTINGS_COLUMN_downloads_extract:
        value = db_value_int(settings->downloads_extract);
        break;
    case DB_SETTINGS_COLUMN_ext_background_add:
        value = db_value_int(settings->ext_background_add);
        break;
    case DB_SETTINGS_COLUMN_ext_highlight_tags:
        value = db_value_int(settings->ext_highlight_tags);
        break;
    case DB_SETTINGS_COLUMN_ext_icon_glow:
        value = db_value_int(settings->ext_icon_glow);
        break;
    case DB_SETTINGS_COLUMN_filter_all_tabs:
        value = db_value_int(settings->filter_all_tabs);
        break;
    case DB_SETTINGS_COLUMN_fit_images:
        value = db_value_int(settings->fit_images);
        break;
    case DB_SETTINGS_COLUMN_github_token:
        value = db_value_mstring(settings->github_token);
        break;
    case DB_SETTINGS_COLUMN_grid_columns:
        value = db_value_int(settings->grid_columns);
        break;
    case DB_SETTINGS_COLUMN_hidden_timeline_events:
        json_object* hidden_timeline_events_json = json_object_new_array();
        for(game_timeline_event_type_t ev = 1; ev < _GAME_TIMELINE_EVENT_MAX; ev++) {
            if(settings->hidden_timeline_events[ev] == false) continue;
            json_object_array_add(hidden_timeline_events_json, json_object_new_int(ev));
        }
        value = db_value_json(hidden_timeline_events_json);
        json_object_put(hidden_timeline_events_json);
        break;
    case DB_SETTINGS_COLUMN_hide_empty_tabs:
        value = db_value_int(settings->hide_empty_tabs);
        break;
    case DB_SETTINGS_COLUMN_highlight_tags:
        value = db_value_int(settings->highlight_tags);
        break;
    case DB_SETTINGS_COLUMN_ignore_semaphore_timeouts:
        value = db_value_int(settings->ignore_semaphore_timeouts);
        break;
    case DB_SETTINGS_COLUMN_image_io_threads:
        value = db_value_int(settings->image_io_threads);
        break;
    case DB_SETTINGS_COLUMN_image_decode_threads:
        value = db_value_int(settings->image_decode_threads);
        break;
    case DB_SETTINGS_COLUMN_image_decode_gif_max:
        value = db_value_int(settings->image_decode_gif_max);
        break;
    case DB_SETTINGS_COLUMN_independent_tab_views:
        value = db_value_int(settings->independent_tab_views);
        break;
    case DB_SETTINGS_COLUMN_insecure_ssl:
        value = db_value_int(settings->insecure_ssl);
        break;
    case DB_SETTINGS_COLUMN_interface_scaling:
        value = db_value_float(settings->interface_scaling);
        break;
    case DB_SETTINGS_COLUMN_last_successful_refresh:
        value = db_value_int(settings->last_successful_refresh);
        break;
    case DB_SETTINGS_COLUMN_manual_sort_list:
        json_object* manual_sort_list_json = json_object_new_array_ext(
            game_ptr_array_size(settings->manual_sort_list));
        for each(game_ptr*, game, game_ptr_array_t, settings->manual_sort_list) {
            json_object_array_add(manual_sort_list_json, json_object_new_int((*game)->id));
        }
        value = db_value_json(manual_sort_list_json);
        json_object_put(manual_sort_list_json);
        break;
    case DB_SETTINGS_COLUMN_mark_installed_after_add:
        value = db_value_int(settings->mark_installed_after_add);
        break;
    case DB_SETTINGS_COLUMN_max_connections:
        value = db_value_int(settings->max_connections);
        break;
    case DB_SETTINGS_COLUMN_max_retries:
        value = db_value_int(settings->max_retries);
        break;
    case DB_SETTINGS_COLUMN_notifs_show_update_banner:
        value = db_value_int(settings->notifs_show_update_banner);
        break;
    case DB_SETTINGS_COLUMN_play_gifs:
        value = db_value_int(settings->play_gifs);
        break;
    case DB_SETTINGS_COLUMN_play_gifs_unfocused:
        value = db_value_int(settings->play_gifs_unfocused);
        break;
    case DB_SETTINGS_COLUMN_preload_nearby_images:
        value = db_value_int(settings->preload_nearby_images);
        break;
    case DB_SETTINGS_COLUMN_previews_enabled:
        value = db_value_int(settings->previews_enabled);
        break;
    case DB_SETTINGS_COLUMN_previews_height:
        value = db_value_int(settings->previews_height);
        break;
    case DB_SETTINGS_COLUMN_proxy_type:
        value = db_value_int(settings->proxy_type);
        break;
    case DB_SETTINGS_COLUMN_proxy_host:
        value = db_value_mstring(settings->proxy_host);
        break;
    case DB_SETTINGS_COLUMN_proxy_port:
        value = db_value_int(settings->proxy_port);
        break;
    case DB_SETTINGS_COLUMN_proxy_username:
        value = db_value_mstring(settings->proxy_username);
        break;
    case DB_SETTINGS_COLUMN_proxy_password:
        value = db_value_mstring(settings->proxy_password);
        break;
    case DB_SETTINGS_COLUMN_quick_filters:
        value = db_value_int(settings->quick_filters);
        break;
    case DB_SETTINGS_COLUMN_refresh_archived_games:
        value = db_value_int(settings->refresh_archived_games);
        break;
    case DB_SETTINGS_COLUMN_refresh_completed_games:
        value = db_value_int(settings->refresh_completed_games);
        break;
    case DB_SETTINGS_COLUMN_request_timeout:
        value = db_value_int(settings->request_timeout);
        break;
    case DB_SETTINGS_COLUMN_rpc_enabled:
        value = db_value_int(settings->rpc_enabled);
        break;
    case DB_SETTINGS_COLUMN_rpdl_password:
        value = db_value_mstring(settings->rpdl_password);
        break;
    case DB_SETTINGS_COLUMN_rpdl_token:
        value = db_value_mstring(settings->rpdl_token);
        break;
    case DB_SETTINGS_COLUMN_rpdl_username:
        value = db_value_mstring(settings->rpdl_username);
        break;
    case DB_SETTINGS_COLUMN_scroll_amount:
        value = db_value_float(settings->scroll_amount);
        break;
    case DB_SETTINGS_COLUMN_scroll_smooth:
        value = db_value_int(settings->scroll_smooth);
        break;
    case DB_SETTINGS_COLUMN_scroll_smooth_speed:
        value = db_value_float(settings->scroll_smooth_speed);
        break;
    case DB_SETTINGS_COLUMN_select_executable_after_add:
        value = db_value_int(settings->select_executable_after_add);
        break;
    case DB_SETTINGS_COLUMN_show_remove_btn:
        value = db_value_int(settings->show_remove_btn);
        break;
    case DB_SETTINGS_COLUMN_software_webview:
        value = db_value_int(settings->software_webview);
        break;
    case DB_SETTINGS_COLUMN_start_in_background:
        value = db_value_int(settings->start_in_background);
        break;
    case DB_SETTINGS_COLUMN_start_refresh:
        value = db_value_int(settings->start_refresh);
        break;
    case DB_SETTINGS_COLUMN_style_accent:
        value = db_value_imcolor4(settings->style_accent);
        break;
    case DB_SETTINGS_COLUMN_style_alt_bg:
        value = db_value_imcolor4(settings->style_alt_bg);
        break;
    case DB_SETTINGS_COLUMN_style_bg:
        value = db_value_imcolor4(settings->style_bg);
        break;
    case DB_SETTINGS_COLUMN_style_border:
        value = db_value_imcolor4(settings->style_border);
        break;
    case DB_SETTINGS_COLUMN_style_corner_radius:
        value = db_value_int(settings->style_corner_radius);
        break;
    case DB_SETTINGS_COLUMN_style_text:
        value = db_value_imcolor4(settings->style_text);
        break;
    case DB_SETTINGS_COLUMN_style_text_dim:
        value = db_value_imcolor4(settings->style_text_dim);
        break;
    case DB_SETTINGS_COLUMN_table_header_outside_list:
        value = db_value_int(settings->table_header_outside_list);
        break;
    case DB_SETTINGS_COLUMN_tags_highlights:
        json_object* tags_highlights_json = json_object_new_object();
        for(game_tag_t tag = 1; tag < _GAME_TAG_MAX; tag++) {
            if(settings->tags_highlights[tag] == TAG_HIGHLIGHT_NONE) continue;
            char tag_key[8];
            snprintf(tag_key, sizeof(tag_key), "%d", tag);
            json_object_object_add_unique(
                tags_highlights_json,
                tag_key,
                json_object_new_int(settings->tags_highlights[tag]));
        }
        value = db_value_json(tags_highlights_json);
        json_object_put(tags_highlights_json);
        break;
    case DB_SETTINGS_COLUMN_tex_compress:
        value = db_value_int(settings->tex_compress);
        break;
    case DB_SETTINGS_COLUMN_tex_compress_covers:
        value = db_value_int(settings->tex_compress_covers);
        break;
    case DB_SETTINGS_COLUMN_tex_compress_previews:
        value = db_value_int(settings->tex_compress_previews);
        break;
    case DB_SETTINGS_COLUMN_tex_compress_replace:
        value = db_value_int(settings->tex_compress_replace);
        break;
    case DB_SETTINGS_COLUMN_timestamp_format:
        value = db_value_mstring(settings->timestamp_format);
        break;
    case DB_SETTINGS_COLUMN_unload_offscreen_images:
        value = db_value_int(settings->unload_offscreen_images);
        break;
    case DB_SETTINGS_COLUMN_vsync:
        value = db_value_int(settings->vsync);
        break;
    case DB_SETTINGS_COLUMN_weighted_score:
        value = db_value_int(settings->weighted_score);
        break;
    case DB_SETTINGS_COLUMN_wine_extra_runners_dirs:
        json_object* wine_extra_runners_dirs_json = json_object_new_object();
        for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
            if(m_string_list_empty_p(settings->wine_extra_runners_dirs[os])) continue;
            json_object* dirs_json = json_object_new_array();
            for each(m_string_t*, dir, m_string_list_t, settings->wine_extra_runners_dirs[os]) {
                json_object_array_add(dirs_json, json_object_new_string(m_string_get_cstr(*dir)));
            }
            db_json_os_dict_add(wine_extra_runners_dirs_json, os, dirs_json);
        }
        value = db_value_json(wine_extra_runners_dirs_json);
        json_object_put(wine_extra_runners_dirs_json);
        break;
    case DB_SETTINGS_COLUMN_wine_prefixes_dir:
        value = db_value_os_paths(settings->wine_prefixes_dir);
        break;
    case DB_SETTINGS_COLUMN_zoom_area:
        value = db_value_int(settings->zoom_area);
        break;
    case DB_SETTINGS_COLUMN_zoom_enabled:
        value = db_value_int(settings->zoom_enabled);
        break;
    case DB_SETTINGS_COLUMN_zoom_times:
        value = db_value_float(settings->zoom_times);
        break;
    }
    db_save_column(db, &db_settings_table, column, 0, value);
}
