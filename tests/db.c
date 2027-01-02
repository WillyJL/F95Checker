#define TEST_SUITE "db"
#include "test.h"

#include <dirent.h>

#include "app/app.h"
#include "db/_db.h"

// Built with SQLITE_OMIT_AUTOINIT, and db_free() shuts sqlite down
static sqlite3* db_open_raw(plat_path_t* dir) {
    plat_assert(sqlite3_initialize() == SQLITE_OK);
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, DB_FILE_NAME);
    sqlite3* conn;
    plat_assert(sqlite3_open(plat_path_cstr(path), &conn) == SQLITE_OK);
    plat_path_free(path);
    return conn;
}

static void db_exec_raw(sqlite3* conn, const char* sql) {
    char* error = NULL;
    if(sqlite3_exec(conn, sql, NULL, NULL, &error) != SQLITE_OK) {
        plat_crash("%s", error);
    }
}

static bool db_has_column(sqlite3* conn, const char* table, const char* column) {
    return sqlite3_table_column_metadata(conn, NULL, table, column, NULL, NULL, NULL, NULL, NULL) ==
           SQLITE_OK;
}

static const char* db_column_type(sqlite3* conn, const char* table, const char* column) {
    static char type[32];
    const char* decl_type = NULL;
    sqlite3_table_column_metadata(conn, NULL, table, column, &decl_type, NULL, NULL, NULL, NULL);
    snprintf(type, sizeof(type), "%s", decl_type != NULL ? decl_type : "");
    return type;
}

static int32_t db_user_version(sqlite3* conn) {
    sqlite3_stmt* stmt;
    int32_t version = -1;
    if(sqlite3_prepare_v2(conn, "PRAGMA user_version", -1, &stmt, NULL) == SQLITE_OK &&
       sqlite3_step(stmt) == SQLITE_ROW) {
        version = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return version;
}

static size_t dir_count_prefixed(plat_path_t* dir, const char* prefix) {
    size_t count = 0;
    DIR* d = opendir(plat_path_cstr(dir));
    plat_assert(d != NULL);
    struct dirent* entry;
    while((entry = readdir(d)) != NULL) {
        if(strncmp(entry->d_name, prefix, strlen(prefix)) == 0) count++;
    }
    closedir(d);
    return count;
}

static tab_ptr app_find_tab(app_t* app, tab_id_t id) {
    for each(tab_t*, tab, tab_list_t, app->tabs) {
        if((*tab)->id == id) return *tab;
    }
    return NULL;
}

static game_t* app_find_game(app_t* app, game_id_t id) {
    game_ptr* game = game_ptr_dict_get(app->games, id);
    return game != NULL ? *game : NULL;
}

static const char* str_list_at(m_string_list_ptr list, size_t index) {
    size_t i = 0;
    for each(m_string_t*, str, m_string_list_t, list) {
        if(i++ == index) return m_string_get_cstr(*str);
    }
    return NULL;
}

TEST(color_hex_round_trip) {
    CHECK(sqlite3_initialize() == SQLITE_OK);
    sqlite3* conn;
    CHECK(sqlite3_open(":memory:", &conn) == SQLITE_OK);
    sqlite3_stmt* stmt;
    CHECK(sqlite3_prepare_v2(conn, "SELECT ?", -1, &stmt, NULL) == SQLITE_OK);

    for(int32_t v = 0; v <= 255; v++) {
        char hex[8];
        snprintf(hex, sizeof(hex), "#%02x%02x%02x", v, 255 - v, v / 2);
        CHECK(sqlite3_bind_text(stmt, 1, hex, -1, SQLITE_STATIC) == SQLITE_OK);
        CHECK(sqlite3_step(stmt) == SQLITE_ROW);
        ImColor4 color = sqlite3_column_imcolor4(stmt, 0);
        CHECK(sqlite3_reset(stmt) == SQLITE_OK);

        db_value_t value = db_value_imcolor4(color);
        CHECK_INT(value.type, DB_VALUE_TYPE_TEXT);
        CHECK_STR(value.text, hex);
        free(value.text);
    }

    // Alpha is kept, and only written when it's not opaque, Python reads either form
    const char* const alpha_cases[][2] = {
        {"#12345680", "#12345680"},
        {"#123456ff", "#123456"},
        {"#123456", "#123456"},
    };
    for(size_t i = 0; i < ARRAY_LEN(alpha_cases); i++) {
        CHECK(sqlite3_bind_text(stmt, 1, alpha_cases[i][0], -1, SQLITE_STATIC) == SQLITE_OK);
        CHECK(sqlite3_step(stmt) == SQLITE_ROW);
        ImColor4 color = sqlite3_column_imcolor4(stmt, 0);
        CHECK(sqlite3_reset(stmt) == SQLITE_OK);
        db_value_t value = db_value_imcolor4(color);
        CHECK_STR(value.text, alpha_cases[i][1]);
        free(value.text);
    }

    sqlite3_finalize(stmt);
    sqlite3_close(conn);
}

TEST(game_round_trip) {
    plat_path_t* dir = test_temp_dir_init();
    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);

    tab_ptr tab = app_tab_create(app);
    label_ptr label_a = app_label_create(app);
    label_ptr label_b = app_label_create(app);
    const tab_id_t tab_id = tab->id;
    const label_id_t label_a_id = label_a->id;
    const label_id_t label_b_id = label_b->id;

    game_t* game = app_game_create(app, 1234);
    CHECK_INT(game->id, 1234);
    CHECK(!game->custom);
    CHECK_MSTR(game->name, "Unknown (1234)");

    game->playtime = 12345.5;
    m_string_set(game->launch_wrapper[PLAT_OS_WINDOWS], "wrapper.exe %command%");
    m_string_set(game->launch_wrapper[PLAT_OS_LINUX], "gamemoderun %command%");
    m_string_set(game->name, "Some \"Game\" \xe2\x9c\x93");
    m_string_set(game->version, "v1.2");
    m_string_set(game->developer, "Dev");
    game->type = GAME_TYPE_RENPY;
    game->status = GAME_STATUS_COMPLETED;
    m_string_set(game->url, "https://f95zone.to/threads/1234/");
    game->added_on = 1700000000;
    game->last_updated = 1700000100;
    game->last_full_check = 1700000200;
    m_string_set(game->last_check_version, "v1.1");
    game->last_launched = 1700000300;
    game->score = 4.25;
    game->votes = 321;
    game->rating = 3.5;
    m_string_set(game->finished, "v1.1");
    m_string_set(game->installed, "v1.2");
    game->updated = true;
    game->archived = true;
    m_string_set(*m_string_list_push_back_new(game->executables), "/games/a b/game.sh");
    m_string_set(*m_string_list_push_back_new(game->executables), "C:\\Games\\game.exe");
    m_string_set(game->description, "Line 1\nLine 2");
    m_string_set(game->changelog, "Changes");
    m_bitset_set_at(game->tags, 1, true);
    m_bitset_set_at(game->tags, _GAME_TAG_MAX - 1, true);
    m_string_set(*m_string_list_push_back_new(game->unknown_tags), "weird tag");
    game->unknown_tags_flag = true;
    label_ptr_list_push_back(game->labels, label_b);
    label_ptr_list_push_back(game->labels, label_a);
    game->tab = tab;
    m_string_set(game->notes, "My notes");
    m_string_set(game->image_url, "https://example.com/image.png");
    m_string_set(*m_string_list_push_back_new(game->previews_urls), "https://example.com/1.png");
    game_download_t download;
    game_download_init(download);
    m_string_set(download->text, "Win/Linux");
    game_download_link_t link;
    game_download_link_init(link);
    m_string_set(link->label, "Mega");
    m_string_set(link->url, "https://mega.nz/x");
    game_download_link_list_push_back_move(download->links, &link);
    game_download_list_push_back_move(game->downloads, &download);
    game->reviews_total = 7;
    game_review_t review;
    game_review_init(review);
    m_string_set(review->user, "someone");
    review->score = 4.5;
    m_string_set(review->message, "Good");
    review->likes = 3;
    review->timestamp = 1700000400;
    game_review_list_push_back_move(game->reviews, &review);

    for(db_games_column_t column = 0; column <= DB_GAMES_COLUMN_reviews; column++) {
        app_game_changed(app, game, column);
    }
    app_free(app);

    app = app_init(dir, NULL);
    CHECK(app != NULL);
    game = app_find_game(app, 1234);
    CHECK(game != NULL);
    CHECK(!game->custom);
    CHECK_MSTR(game->name, "Some \"Game\" \xe2\x9c\x93");
    CHECK_MSTR(game->version, "v1.2");
    CHECK_MSTR(game->developer, "Dev");
    CHECK_INT(game->type, GAME_TYPE_RENPY);
    CHECK_INT(game->status, GAME_STATUS_COMPLETED);
    CHECK_MSTR(game->url, "https://f95zone.to/threads/1234/");
    CHECK_INT(game->added_on, 1700000000);
    CHECK_INT(game->last_updated, 1700000100);
    CHECK_INT(game->last_full_check, 1700000200);
    CHECK_MSTR(game->last_check_version, "v1.1");
    CHECK_INT(game->last_launched, 1700000300);
    CHECK_FLOAT(game->playtime, 12345.5);
    CHECK_MSTR(game->launch_wrapper[PLAT_OS_WINDOWS], "wrapper.exe %command%");
    CHECK_MSTR(game->launch_wrapper[PLAT_OS_LINUX], "gamemoderun %command%");
    CHECK_MSTR(game->launch_wrapper[PLAT_OS_MACOS], "");
    CHECK_FLOAT(game->score, 4.25);
    CHECK_INT(game->votes, 321);
    CHECK_FLOAT(game->rating, 3.5);
    CHECK_MSTR(game->finished, "v1.1");
    CHECK_MSTR(game->installed, "v1.2");
    CHECK(game->updated);
    CHECK(game->archived);
    CHECK_INT(m_string_list_size(game->executables), 2);
    CHECK_STR(str_list_at(game->executables, 0), "/games/a b/game.sh");
    CHECK_STR(str_list_at(game->executables, 1), "C:\\Games\\game.exe");
    CHECK_MSTR(game->description, "Line 1\nLine 2");
    CHECK_MSTR(game->changelog, "Changes");
    CHECK(m_bitset_get(game->tags, 1));
    CHECK(m_bitset_get(game->tags, _GAME_TAG_MAX - 1));
    CHECK(!m_bitset_get(game->tags, 2));
    CHECK_INT(m_string_list_size(game->unknown_tags), 1);
    CHECK_MSTR(*m_string_list_front(game->unknown_tags), "weird tag");
    CHECK(game->unknown_tags_flag);
    // Back in position order
    CHECK_INT(label_ptr_list_size(game->labels), 2);
    CHECK_INT((*label_ptr_list_front(game->labels))->id, label_a_id);
    CHECK_INT((*label_ptr_list_back(game->labels))->id, label_b_id);
    CHECK(game->tab == app_find_tab(app, tab_id));
    CHECK_MSTR(game->notes, "My notes");
    CHECK_MSTR(game->image_url, "https://example.com/image.png");
    CHECK_INT(m_string_list_size(game->previews_urls), 1);
    CHECK_MSTR(*m_string_list_front(game->previews_urls), "https://example.com/1.png");
    CHECK_INT(game_download_list_size(game->downloads), 1);
    game_download_t* loaded_download = game_download_list_front(game->downloads);
    CHECK_MSTR((*loaded_download)->text, "Win/Linux");
    CHECK_INT(game_download_link_list_size((*loaded_download)->links), 1);
    game_download_link_t* loaded_link = game_download_link_list_front((*loaded_download)->links);
    CHECK_MSTR((*loaded_link)->label, "Mega");
    CHECK_MSTR((*loaded_link)->url, "https://mega.nz/x");
    CHECK_INT(game->reviews_total, 7);
    CHECK_INT(game_review_list_size(game->reviews), 1);
    game_review_t* loaded_review = game_review_list_front(game->reviews);
    CHECK_MSTR((*loaded_review)->user, "someone");
    CHECK_FLOAT((*loaded_review)->score, 4.5);
    CHECK_MSTR((*loaded_review)->message, "Good");
    CHECK_INT((*loaded_review)->likes, 3);
    CHECK_INT((*loaded_review)->timestamp, 1700000400);

    app_free(app);
    test_temp_dir_free(dir);
}

TEST(settings_round_trip) {
    plat_path_t* dir = test_temp_dir_init();
    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);

    // Defaults of a fresh db
    CHECK(app->settings->display_tab == NULL);
    CHECK(app->settings->unload_offscreen_images);
    CHECK(app->settings->downloads_extract);
    CHECK_INT(app->settings->image_io_threads, 4);
    CHECK_INT(app->settings->previews_height, 200);
    CHECK_INT(app->settings->anim_compress_covers, ANIM_COMPRESS_AV1);
    CHECK_INT(app->settings->anim_compress_previews, ANIM_COMPRESS_AV1);
    CHECK(app->settings->tex_compress_covers);
    CHECK(!app->settings->tex_compress_previews);
    CHECK_INT(game_ptr_array_size(app->settings->manual_sort_list), 0);
    db_value_t accent = db_value_imcolor4(app->settings->style_accent);
    CHECK_STR(accent.text, SETTINGS_DEF_STYLE_ACCENT);
    free(accent.text);

    tab_ptr tab = app_tab_create(app);
    const tab_id_t tab_id = tab->id;
    game_t* game_a = app_game_create(app, 1);
    game_t* game_b = app_game_create(app, 2);
    settings_t* settings = app->settings;
    settings->display_tab = tab;
    game_ptr_array_push_back(settings->manual_sort_list, game_b);
    game_ptr_array_push_back(settings->manual_sort_list, game_a);
    settings->bg_refresh_interval = 123;
    settings->vsync = false;
    m_string_set(settings->browser_custom_arguments, "--foo 'bar baz'");
    settings->style_accent = (ImColor4){1.0f, 0.5f, 0.0f, 1.0f};
    plat_path_set(settings->default_exe_dir[PLAT_OS], "/some/dir");
    settings->tags_highlights[1] = TAG_HIGHLIGHT_POSITIVE;
    settings->hidden_timeline_events[GAME_TIMELINE_EVENT_LAUNCHED] = true;
    settings->app_beta_updates = true;
    settings->downloads_extract = false;
    m_string_set(settings->github_token, "ghp_token");
    settings->image_io_threads = 7;
    settings->image_decode_threads = 5;
    settings->image_decode_gif_max = 1;
    settings->previews_enabled = true;
    settings->previews_height = 321;
    settings->anim_compress_covers = ANIM_COMPRESS_TEXTURE;
    settings->anim_compress_previews = ANIM_COMPRESS_DISABLED;
    settings->tex_compress_covers = false;
    settings->tex_compress_previews = true;
    m_string_set(settings->default_launch_wrapper[PLAT_OS_LINUX][GAME_TYPE_RENPY], "renpy-wrap");
    m_string_set(settings->default_launch_wrapper[PLAT_OS_WINDOWS][GAME_TYPE_UNITY], "unity-wrap");
    m_string_set(
        *m_string_list_push_back_new(settings->wine_extra_runners_dirs[PLAT_OS_LINUX]),
        "/a");
    m_string_set(
        *m_string_list_push_back_new(settings->wine_extra_runners_dirs[PLAT_OS_LINUX]),
        "/b");
    plat_path_set(settings->wine_prefixes_dir[PLAT_OS_MACOS], "/prefixes");
    for(db_settings_column_t column = 0; column <= DB_SETTINGS_COLUMN_zoom_times; column++) {
        app_setting_changed(app, column);
    }
    app_setting_changed(app, DB_SETTINGS_COLUMN_display_tab);
    app_setting_changed(app, DB_SETTINGS_COLUMN_manual_sort_list);
    app_setting_changed(app, DB_SETTINGS_COLUMN_bg_refresh_interval);
    app_setting_changed(app, DB_SETTINGS_COLUMN_vsync);
    app_setting_changed(app, DB_SETTINGS_COLUMN_browser_custom_arguments);
    app_setting_changed(app, DB_SETTINGS_COLUMN_style_accent);
    app_setting_changed(app, DB_SETTINGS_COLUMN_default_exe_dir);
    app_setting_changed(app, DB_SETTINGS_COLUMN_tags_highlights);
    app_setting_changed(app, DB_SETTINGS_COLUMN_hidden_timeline_events);
    app_free(app);

    app = app_init(dir, NULL);
    CHECK(app != NULL);
    settings = app->settings;
    CHECK(settings->display_tab == app_find_tab(app, tab_id));
    CHECK_INT(game_ptr_array_size(settings->manual_sort_list), 2);
    CHECK_INT((*game_ptr_array_get(settings->manual_sort_list, 0))->id, 2);
    CHECK_INT((*game_ptr_array_get(settings->manual_sort_list, 1))->id, 1);
    CHECK_INT(settings->bg_refresh_interval, 123);
    CHECK(!settings->vsync);
    CHECK_MSTR(settings->browser_custom_arguments, "--foo 'bar baz'");
    accent = db_value_imcolor4(settings->style_accent);
    CHECK_STR(accent.text, "#ff7f00");
    free(accent.text);
    CHECK_STR(plat_path_cstr(settings->default_exe_dir[PLAT_OS]), "/some/dir");
    CHECK_INT(settings->tags_highlights[1], TAG_HIGHLIGHT_POSITIVE);
    CHECK_INT(settings->tags_highlights[2], TAG_HIGHLIGHT_NONE);
    CHECK(settings->hidden_timeline_events[GAME_TIMELINE_EVENT_LAUNCHED]);
    CHECK(!settings->hidden_timeline_events[GAME_TIMELINE_EVENT_ADDED]);
    CHECK(settings->app_beta_updates);
    CHECK(!settings->downloads_extract);
    CHECK_MSTR(settings->github_token, "ghp_token");
    CHECK_INT(settings->image_io_threads, 7);
    CHECK_INT(settings->image_decode_threads, 5);
    CHECK_INT(settings->image_decode_gif_max, 1);
    CHECK(settings->previews_enabled);
    CHECK_INT(settings->previews_height, 321);
    CHECK_INT(settings->anim_compress_covers, ANIM_COMPRESS_TEXTURE);
    CHECK_INT(settings->anim_compress_previews, ANIM_COMPRESS_DISABLED);
    CHECK(!settings->tex_compress_covers);
    CHECK(settings->tex_compress_previews);
    CHECK_MSTR(settings->default_launch_wrapper[PLAT_OS_LINUX][GAME_TYPE_RENPY], "renpy-wrap");
    CHECK_MSTR(settings->default_launch_wrapper[PLAT_OS_WINDOWS][GAME_TYPE_UNITY], "unity-wrap");
    CHECK_MSTR(settings->default_launch_wrapper[PLAT_OS_LINUX][GAME_TYPE_UNITY], "");
    CHECK_INT(m_string_list_size(settings->wine_extra_runners_dirs[PLAT_OS_LINUX]), 2);
    CHECK_STR(str_list_at(settings->wine_extra_runners_dirs[PLAT_OS_LINUX], 1), "/b");
    CHECK_INT(m_string_list_size(settings->wine_extra_runners_dirs[PLAT_OS_WINDOWS]), 0);
    CHECK_STR(plat_path_cstr(settings->wine_prefixes_dir[PLAT_OS_MACOS]), "/prefixes");

    app_free(app);
    test_temp_dir_free(dir);
}

TEST(timeline_events) {
    plat_path_t* dir = test_temp_dir_init();
    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);

    game_t* game = app_game_create(app, 5);
    m_string_list_t arguments;
    m_string_list_init(arguments);
    m_string_set(*m_string_list_push_back_new(arguments), "v1");
    m_string_set(*m_string_list_push_back_new(arguments), "v2");
    db_create_game_timeline_event(app->db, game, GAME_TIMELINE_EVENT_CHANGED_VERSION, arguments);
    m_string_list_clear(arguments);
    CHECK_INT(game_timeline_event_list_size(game->timeline_events), 1);
    app_free(app);

    app = app_init(dir, NULL);
    CHECK(app != NULL);
    game = app_find_game(app, 5);
    CHECK(game != NULL);
    CHECK_INT(game_timeline_event_list_size(game->timeline_events), 1);
    game_timeline_event_t* event = game_timeline_event_list_front(game->timeline_events);
    CHECK_INT((*event)->type, GAME_TIMELINE_EVENT_CHANGED_VERSION);
    CHECK_INT(m_string_list_size((*event)->arguments), 2);
    CHECK_STR(str_list_at((*event)->arguments, 0), "v1");
    CHECK_STR(str_list_at((*event)->arguments, 1), "v2");

    app_game_delete(app, game);
    app_free(app);

    sqlite3* conn = db_open_raw(dir);
    sqlite3_stmt* stmt;
    CHECK(
        sqlite3_prepare_v2(conn, "SELECT COUNT(*) FROM timeline_events", -1, &stmt, NULL) ==
        SQLITE_OK);
    CHECK(sqlite3_step(stmt) == SQLITE_ROW);
    CHECK_INT(sqlite3_column_int(stmt, 0), 0);
    sqlite3_finalize(stmt);
    sqlite3_close(conn);

    test_temp_dir_free(dir);
}

// Schema and data as the Python version of the app writes it
static const char db_python_fixture[] =
    "CREATE TABLE settings ("
    "_ INTEGER PRIMARY KEY CHECK (_=0), app_beta_updates INTEGER DEFAULT 0,"
    "background_on_close INTEGER DEFAULT 0, bg_notifs_interval INTEGER DEFAULT 15,"
    "bg_refresh_interval INTEGER DEFAULT 30, browser_custom_arguments TEXT DEFAULT \"\","
    "browser_custom_executable TEXT DEFAULT \"\", browser_html INTEGER DEFAULT 0,"
    "browser_private INTEGER DEFAULT 0, browser INTEGER DEFAULT 0,"
    "cell_image_ratio REAL DEFAULT 3.0, check_notifs INTEGER DEFAULT 0,"
    "compact_timeline INTEGER DEFAULT 0, confirm_on_remove INTEGER DEFAULT 1,"
    "copy_urls_as_bbcode INTEGER DEFAULT 0, datestamp_format TEXT DEFAULT \"%b %d, %Y\","
    "default_exe_dir TEXT DEFAULT \"{}\", default_launch_wrapper TEXT DEFAULT \"{}\","
    "default_tab_is_new INTEGER DEFAULT 0, display_mode INTEGER DEFAULT 1,"
    "display_tab INTEGER DEFAULT NULL, downloads_dir TEXT DEFAULT \"{}\","
    "downloads_extract INTEGER DEFAULT 1, ext_background_add INTEGER DEFAULT 1,"
    "ext_highlight_tags INTEGER DEFAULT 1, ext_icon_glow INTEGER DEFAULT 1,"
    "filter_all_tabs INTEGER DEFAULT 0, fit_images INTEGER DEFAULT 0,"
    "github_token TEXT DEFAULT \"\", grid_columns INTEGER DEFAULT 3,"
    "hidden_timeline_events TEXT DEFAULT \"[]\", hide_empty_tabs INTEGER DEFAULT 0,"
    "highlight_tags INTEGER DEFAULT 1, ignore_semaphore_timeouts INTEGER DEFAULT 0,"
    "image_io_threads INTEGER DEFAULT 4, image_decode_threads INTEGER DEFAULT 3,"
    "image_decode_gif_max INTEGER DEFAULT 2, independent_tab_views INTEGER DEFAULT 0,"
    "insecure_ssl INTEGER DEFAULT 0, interface_scaling REAL DEFAULT 1.0,"
    "last_successful_refresh INTEGER DEFAULT 0, manual_sort_list TEXT DEFAULT \"[]\","
    "mark_installed_after_add INTEGER DEFAULT 0, max_connections INTEGER DEFAULT 10,"
    "max_retries INTEGER DEFAULT 2, notifs_show_update_banner INTEGER DEFAULT 1,"
    "play_gifs INTEGER DEFAULT 1, play_gifs_unfocused INTEGER DEFAULT 0,"
    "preload_nearby_images INTEGER DEFAULT 0, previews_enabled INTEGER DEFAULT 0,"
    "previews_height INTEGER DEFAULT 200, proxy_type INTEGER DEFAULT 1,"
    "proxy_host TEXT DEFAULT \"\", proxy_port INTEGER DEFAULT 8080,"
    "proxy_username TEXT DEFAULT \"\", proxy_password TEXT DEFAULT \"\","
    "quick_filters INTEGER DEFAULT 1, refresh_archived_games INTEGER DEFAULT 1,"
    "refresh_completed_games INTEGER DEFAULT 1, request_timeout INTEGER DEFAULT 30,"
    "rpc_enabled INTEGER DEFAULT 1, rpdl_password TEXT DEFAULT \"\","
    "rpdl_token TEXT DEFAULT \"\", rpdl_username TEXT DEFAULT \"\","
    "scroll_amount REAL DEFAULT 1.0, scroll_smooth INTEGER DEFAULT 1,"
    "scroll_smooth_speed REAL DEFAULT 8.0, select_executable_after_add INTEGER DEFAULT 0,"
    "show_remove_btn INTEGER DEFAULT 0, software_webview INTEGER DEFAULT 0,"
    "start_in_background INTEGER DEFAULT 0, start_refresh INTEGER DEFAULT 0,"
    "style_accent TEXT DEFAULT \"#d4202e\", style_alt_bg TEXT DEFAULT \"#101010\","
    "style_bg TEXT DEFAULT \"#0a0a0a\", style_border TEXT DEFAULT \"#454545\","
    "style_corner_radius INTEGER DEFAULT 6, style_text TEXT DEFAULT \"#ffffff\","
    "style_text_dim TEXT DEFAULT \"#808080\", table_header_outside_list INTEGER DEFAULT 1,"
    "tags_highlights TEXT DEFAULT \"{}\", tex_compress INTEGER DEFAULT 1,"
    "tex_compress_replace INTEGER DEFAULT 0, timestamp_format TEXT DEFAULT \"%d/%m/%Y %H:%M\","
    "unload_offscreen_images INTEGER DEFAULT 1, vsync_ratio INTEGER DEFAULT 1,"
    "weighted_score INTEGER DEFAULT 0, wine_extra_runners_dirs TEXT DEFAULT \"{}\","
    "wine_prefixes_dir TEXT DEFAULT \"{}\", zoom_area INTEGER DEFAULT 50,"
    "zoom_enabled INTEGER DEFAULT 1, zoom_times REAL DEFAULT 4.0);"

    "CREATE TABLE games ("
    "id INTEGER PRIMARY KEY, custom INTEGER DEFAULT NULL, name TEXT DEFAULT \"\","
    "version TEXT DEFAULT \"Unchecked\", developer TEXT DEFAULT \"\","
    "type INTEGER DEFAULT 23, status INTEGER DEFAULT 5, url TEXT DEFAULT \"\","
    "added_on INTEGER DEFAULT 0, last_updated INTEGER DEFAULT 0,"
    "last_full_check INTEGER DEFAULT 0, last_check_version TEXT DEFAULT \"\","
    "last_launched INTEGER DEFAULT 0, playtime REAL DEFAULT 0, score REAL DEFAULT 0,"
    "votes INTEGER DEFAULT 0, rating REAL DEFAULT 0, finished TEXT DEFAULT \"\","
    "installed TEXT DEFAULT \"\", updated INTEGER DEFAULT NULL, archived INTEGER DEFAULT 0,"
    "executables TEXT DEFAULT \"[]\", launch_wrapper TEXT DEFAULT \"{}\","
    "description TEXT DEFAULT \"\", changelog TEXT DEFAULT \"\", tags TEXT DEFAULT \"[]\","
    "unknown_tags TEXT DEFAULT \"[]\", unknown_tags_flag INTEGER DEFAULT 0,"
    "labels TEXT DEFAULT \"[]\", tab INTEGER DEFAULT NULL, notes TEXT DEFAULT \"\","
    "image_url TEXT DEFAULT \"\", previews_urls TEXT DEFAULT \"[]\","
    "downloads TEXT DEFAULT \"[]\", reviews_total INTEGER DEFAULT 0,"
    "reviews TEXT DEFAULT \"[]\");"

    "CREATE TABLE cookies (key TEXT PRIMARY KEY, value TEXT DEFAULT \"\");"
    "CREATE TABLE labels (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT DEFAULT \"\","
    "color TEXT DEFAULT \"#696969\", position INTEGER DEFAULT 0);"
    "CREATE TABLE tabs (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT DEFAULT \"\","
    "icon TEXT DEFAULT \"\xf3\xb0\x8b\x92\", color TEXT DEFAULT NULL, position INTEGER DEFAULT 0);"
    "CREATE TABLE timeline_events (game_id INTEGER DEFAULT NULL, timestamp INTEGER DEFAULT 0,"
    "arguments TEXT DEFAULT \"[]\", type INTEGER DEFAULT 1);"

    "INSERT INTO settings (_, display_tab, manual_sort_list, style_accent, default_exe_dir,"
    "tags_highlights, hidden_timeline_events, bg_refresh_interval, github_token,"
    "default_launch_wrapper, wine_extra_runners_dirs, wine_prefixes_dir, vsync_ratio, display_mode,"
    "previews_enabled, unload_offscreen_images, preload_nearby_images, tex_compress,"
    "tex_compress_replace, image_io_threads, image_decode_threads, image_decode_gif_max)"
    "VALUES (0, 2, '[20, 999, 10]', '#00ff00', '{\"1\": \"C:\\\\Games\", \"2\": \"/games\"}',"
    "'{\"3\": 2, \"4\": 9}', '[2]', 45, 'tok', '{\"2\": {\"14\": \"wrap\"}}', '{\"2\": [\"/r1\"]}',"
    "'{\"2\": \"/wine\"}', 0, 9, 0, 0, 0, 3, 1, 9, 7, 5);"
    "INSERT INTO tabs (id, name, color, position) VALUES (1, '', NULL, 5), (2, 'Second', "
    "'#123456', 3);"
    "INSERT INTO labels (id, name, color, position) VALUES (1, 'Label', '#abcdef', 1),"
    "(2, 'Other', '#11223380', 0);"
    "INSERT INTO games (id, custom, name, version, type, status, executables, tags, labels, tab,"
    "rating, playtime, launch_wrapper, finished, installed, downloads, reviews) VALUES"
    "(10, 0, 'Game', 'v2', 14, 1, '[\"/a/game.sh\"]', '[1, 3]', '[1, 77, 2]', 2, 4.5, 3600,"
    "'{\"2\": \"gamemoderun %command%\"}', 'v1', 'v2', '[[\"Win\", [[\"Mega\", \"https://mega\"]]]]',"
    "'[{\"user\": \"u\", \"score\": 5, \"message\": \"m\", \"likes\": 1, \"timestamp\": 9}]'),"
    "(20, NULL, 'Old custom', 'v1', 14, 6, '[]', '[]', '[]', 1, 0, 0, '{}', 'True', '', '[]', '[]'),"
    "(30, 0, 'Future', 'v3', 99, 42, '[]', '[]', '[]', NULL, 0, 0, '{}', 'False', '', '[]', '[]');"
    "INSERT INTO timeline_events (game_id, timestamp, arguments, type) VALUES"
    "(10, 100, '[\"v1\", \"v2\"]', 7), (10, 200, '[]', 99), (999, 100, '[]', 1);"
    "INSERT INTO cookies (key, value) VALUES ('xf_user', 'abc');";

TEST(migrate_python_db) {
    plat_path_t* dir = test_temp_dir_init();
    sqlite3* conn = db_open_raw(dir);
    // Python's sqlite allows double quoted strings, ours doesn't by default
    sqlite3_db_config(conn, SQLITE_DBCONFIG_DQS_DDL, 1, NULL);
    sqlite3_db_config(conn, SQLITE_DBCONFIG_DQS_DML, 1, NULL);
    db_exec_raw(conn, db_python_fixture);
    sqlite3_close(conn);

    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);

    CHECK_INT(tab_list_size(app->tabs), 2);
    tab_ptr first = *tab_list_front(app->tabs);
    tab_ptr second = *tab_list_back(app->tabs);
    CHECK_INT(first->id, 2);
    CHECK_MSTR(first->name, "Second");
    CHECK_INT(first->position, 0);
    CHECK_INT(second->id, 1);
    CHECK_INT(second->position, 1);
    CHECK_MSTR(second->name, TAB_DEF_NAME);
    CHECK_FLOAT(second->color.w, 0);
    db_value_t color = db_value_imcolor4(first->color);
    CHECK_STR(color.text, "#123456");
    free(color.text);

    CHECK_INT(label_list_size(app->labels), 2);
    label_ptr other_label = *label_list_front(app->labels);
    label_ptr label = *label_list_back(app->labels);
    CHECK_MSTR(other_label->name, "Other");
    CHECK_MSTR(label->name, "Label");
    color = db_value_imcolor4(other_label->color);
    CHECK_STR(color.text, "#11223380");
    free(color.text);

    settings_t* settings = app->settings;
    CHECK(settings->display_tab == first);
    CHECK_INT(settings->bg_refresh_interval, 45);
    CHECK_INT(game_ptr_array_size(settings->manual_sort_list), 2);
    CHECK_INT((*game_ptr_array_get(settings->manual_sort_list, 0))->id, 20);
    CHECK_INT((*game_ptr_array_get(settings->manual_sort_list, 1))->id, 10);
    color = db_value_imcolor4(settings->style_accent);
    CHECK_STR(color.text, "#00ff00");
    free(color.text);
    CHECK_STR(plat_path_cstr(settings->default_exe_dir[PLAT_OS_WINDOWS]), "C:\\Games");
    CHECK_STR(plat_path_cstr(settings->default_exe_dir[PLAT_OS_LINUX]), "/games");
    CHECK_INT(settings->tags_highlights[3], 2);
    CHECK_INT(settings->tags_highlights[4], TAG_HIGHLIGHT_NONE);
    CHECK(settings->hidden_timeline_events[2]);
    CHECK_MSTR(settings->github_token, "tok");
    CHECK_MSTR(settings->default_launch_wrapper[PLAT_OS_LINUX][GAME_TYPE_RENPY], "wrap");
    CHECK_INT(m_string_list_size(settings->wine_extra_runners_dirs[PLAT_OS_LINUX]), 1);
    CHECK_STR(plat_path_cstr(settings->wine_prefixes_dir[PLAT_OS_LINUX]), "/wine");
    // Image and rendering ones tuned for Python are reset to the defaults once
    CHECK(settings->vsync);
    CHECK(settings->previews_enabled);
    CHECK(settings->unload_offscreen_images);
    CHECK(settings->preload_nearby_images);
    CHECK_INT(settings->tex_compress, TEX_COMPRESS_DISABLED);
    CHECK(!settings->tex_compress_replace);
    CHECK_INT(settings->image_io_threads, 4);
    CHECK_INT(settings->image_decode_threads, 3);
    CHECK_INT(settings->image_decode_gif_max, 2);
    settings->vsync = false;
    app_setting_changed(app, DB_SETTINGS_COLUMN_vsync);
    CHECK_INT(settings->display_mode, DISPLAY_MODE_LIST);
    // Not in Python
    CHECK_INT(settings->anim_compress_covers, ANIM_COMPRESS_AV1);
    CHECK_INT(settings->anim_compress_previews, ANIM_COMPRESS_AV1);
    CHECK(settings->tex_compress_covers);
    CHECK(!settings->tex_compress_previews);

    CHECK_INT(game_ptr_dict_size(app->games), 3);
    game_t* game = app_find_game(app, 10);
    CHECK(game != NULL);
    CHECK(!game->custom);
    CHECK_MSTR(game->name, "Game");
    CHECK_INT(game->type, 14);
    CHECK_FLOAT(game->rating, 4.5);
    CHECK_INT(m_string_list_size(game->executables), 1);
    CHECK_MSTR(*m_string_list_front(game->executables), "/a/game.sh");
    CHECK(m_bitset_get(game->tags, 1));
    CHECK(m_bitset_get(game->tags, 3));
    CHECK(!m_bitset_get(game->tags, 2));
    CHECK_FLOAT(game->playtime, 3600);
    CHECK_MSTR(game->launch_wrapper[PLAT_OS_LINUX], "gamemoderun %command%");
    // Unknown label ids are dropped, the rest go in position order
    CHECK_INT(label_ptr_list_size(game->labels), 2);
    CHECK(*label_ptr_list_front(game->labels) == other_label);
    CHECK(*label_ptr_list_back(game->labels) == label);
    CHECK(game->tab == first);
    // Updated was NULL, so it's derived from installed vs version
    CHECK(!game->updated);
    CHECK_INT(game_download_list_size(game->downloads), 1);
    CHECK_INT(game_review_list_size(game->reviews), 1);
    CHECK_FLOAT((*game_review_list_front(game->reviews))->score, 5);
    // Events of unknown types are skipped
    CHECK_INT(game_timeline_event_list_size(game->timeline_events), 1);

    // Custom was NULL, so it's derived from status, and finished "True" means finished the version
    game = app_find_game(app, 20);
    CHECK(game != NULL);
    CHECK(game->custom);
    CHECK_MSTR(game->finished, "v1");
    CHECK(game->tab == second);

    // Unknown ids become unknown, finished "False" means not finished
    game = app_find_game(app, 30);
    CHECK(game != NULL);
    CHECK_INT(game->type, GAME_TYPE_UNKNOWN);
    CHECK_INT(game->status, GAME_STATUS_UNKNOWN);
    CHECK_MSTR(game->finished, "");

    CHECK_INT(cookie_dict_size(app->cookies), 1);
    app_free(app);

    conn = db_open_raw(dir);
    CHECK(db_has_column(conn, "games", "playtime"));
    CHECK(db_has_column(conn, "games", "launch_wrapper"));
    CHECK(db_has_column(conn, "settings", "github_token"));
    CHECK(db_has_column(conn, "settings", "wine_prefixes_dir"));
    CHECK(db_has_column(conn, "settings", "vsync"));
    CHECK(!db_has_column(conn, "settings", "vsync_ratio"));
    // Orphaned timeline events are cleaned up
    sqlite3_stmt* stmt;
    CHECK(
        sqlite3_prepare_v2(conn, "SELECT COUNT(*) FROM timeline_events", -1, &stmt, NULL) ==
        SQLITE_OK);
    CHECK(sqlite3_step(stmt) == SQLITE_ROW);
    CHECK_INT(sqlite3_column_int(stmt, 0), 2);
    sqlite3_finalize(stmt);
    CHECK_INT(db_user_version(conn), APP_DB_VERSION);
    sqlite3_close(conn);

    // One backup before the first migration step only
    CHECK_INT(dir_count_prefixed(dir, DB_FILE_NAME "_v"), 1);

    // Nothing left to migrate the second time, and settings changed since stay
    app = app_init(dir, NULL);
    CHECK(app != NULL);
    CHECK(!app->settings->vsync);
    app_free(app);
    CHECK_INT(dir_count_prefixed(dir, DB_FILE_NAME "_v"), 1);

    test_temp_dir_free(dir);
}

static const char* db_table_sql(sqlite3* conn, const char* table) {
    static char sql[4096];
    sql[0] = '\0';
    sqlite3_stmt* stmt;
    sqlite3_prepare_v2(conn, "SELECT sql FROM sqlite_master WHERE name = ?", -1, &stmt, NULL);
    sqlite3_bind_text(stmt, 1, table, -1, SQLITE_STATIC);
    if(sqlite3_step(stmt) == SQLITE_ROW) {
        snprintf(sql, sizeof(sql), "%s", (const char*)sqlite3_column_text(stmt, 0));
    }
    sqlite3_finalize(stmt);
    return sql;
}

// Tables only differing in how Python quotes text defaults are kept, ones with other changes aren't
TEST(migrate_python_quotes) {
    plat_path_t* dir = test_temp_dir_init();
    sqlite3* conn = db_open_raw(dir);
    sqlite3_db_config(conn, SQLITE_DBCONFIG_DQS_DDL, 1, NULL);
    sqlite3_db_config(conn, SQLITE_DBCONFIG_DQS_DML, 1, NULL);
    db_exec_raw(conn, db_python_fixture);
    sqlite3_close(conn);

    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);
    app_free(app);

    conn = db_open_raw(dir);
    const bool games_kept = strstr(db_table_sql(conn, "games"), "DEFAULT \"\"") != NULL;
    const bool labels_kept = strstr(db_table_sql(conn, "labels"), "DEFAULT \"#696969\"") != NULL;
    const bool cookies_kept = strstr(db_table_sql(conn, "cookies"), "DEFAULT \"\"") != NULL;
    const bool events_kept = strstr(db_table_sql(conn, "timeline_events"), "DEFAULT \"[]\"") !=
                             NULL;
    // The default tab name changed
    const bool tabs_recreated = strstr(db_table_sql(conn, "tabs"), DB_DEF_TEXT(TAB_DEF_NAME)) !=
                                NULL;
    sqlite3_close(conn);
    test_temp_dir_free(dir);
    CHECK(games_kept);
    CHECK(labels_kept);
    CHECK(cookies_kept);
    CHECK(events_kept);
    CHECK(tabs_recreated);
}

TEST(migrate_columns) {
    plat_path_t* dir = test_temp_dir_init();
    sqlite3* conn = db_open_raw(dir);
    db_exec_raw(
        conn,
        "CREATE TABLE labels (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT DEFAULT '',"
        "position TEXT DEFAULT '0', extra TEXT);"
        "INSERT INTO labels (id, name, position, extra) VALUES (3, 'Kept', '0', 'gone');"
        // Renamed column whose new name also exists already, the old one should just be dropped
        "CREATE TABLE games (id INTEGER PRIMARY KEY, played TEXT DEFAULT '',"
        "finished TEXT DEFAULT '', last_played INTEGER DEFAULT 0);"
        "INSERT INTO games (id, played, finished, last_played) VALUES (1, 'old', 'new', 42);");
    sqlite3_close(conn);

    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);
    CHECK_INT(label_list_size(app->labels), 1);
    label_ptr label = *label_list_front(app->labels);
    CHECK_INT(label->id, 3);
    CHECK_MSTR(label->name, "Kept");
    db_value_t color = db_value_imcolor4(label->color);
    CHECK_STR(color.text, LABEL_DEF_COLOR);
    free(color.text);

    game_t* game = app_find_game(app, 1);
    CHECK(game != NULL);
    CHECK_MSTR(game->finished, "new");
    CHECK_INT(game->last_launched, 42);
    app_free(app);

    conn = db_open_raw(dir);
    CHECK(!db_has_column(conn, "labels", "extra"));
    CHECK_STR(db_column_type(conn, "labels", "position"), "INTEGER");
    CHECK(!db_has_column(conn, "games", "played"));
    CHECK(!db_has_column(conn, "games", "last_played"));
    sqlite3_close(conn);

    test_temp_dir_free(dir);
}

// Starts at the latest version without migrating or backing up, and a newer one is left alone
TEST(version_new) {
    plat_path_t* dir = test_temp_dir_init();
    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);
    app->settings->vsync = false;
    app_setting_changed(app, DB_SETTINGS_COLUMN_vsync);
    app_free(app);
    sqlite3* conn = db_open_raw(dir);
    const int32_t version = db_user_version(conn);
    char newer_sql[64];
    snprintf(newer_sql, sizeof(newer_sql), "PRAGMA user_version = %d", APP_DB_VERSION + 1);
    db_exec_raw(conn, newer_sql);
    sqlite3_close(conn);

    // Refused before anything is changed, columns it doesn't know would be dropped
    m_string_t error;
    m_string_init(error);
    app = app_init(dir, error);
    CHECK(app == NULL);
    CHECK(strstr(m_string_get_cstr(error), "newer version") != NULL);
    m_string_clear(error);
    conn = db_open_raw(dir);
    const int32_t newer = db_user_version(conn);
    sqlite3_stmt* stmt;
    sqlite3_prepare_v2(conn, "SELECT vsync FROM settings", -1, &stmt, NULL);
    CHECK_INT(sqlite3_step(stmt), SQLITE_ROW);
    const int32_t vsync = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    sqlite3_close(conn);
    CHECK_INT(version, APP_DB_VERSION);
    CHECK_INT(newer, APP_DB_VERSION + 1);
    CHECK_INT(vsync, 0);
    CHECK_INT(dir_count_prefixed(dir, DB_FILE_NAME "_v"), 0);
    test_temp_dir_free(dir);
}

// Values from before Python's own migrations, which the C version has to handle at load instead
TEST(migrate_legacy_values) {
    plat_path_t* dir = test_temp_dir_init();
    sqlite3* conn = db_open_raw(dir);
    // Already upgraded, so the settings aren't reset
    db_exec_raw(conn, "PRAGMA user_version = " XSTR(APP_DB_VERSION));
    db_exec_raw(
        conn,
        "CREATE TABLE settings (_ INTEGER PRIMARY KEY CHECK (_=0), default_exe_dir TEXT,"
        "downloads_dir TEXT, anim_compress_covers INTEGER, anim_compress_previews INTEGER);"
        "INSERT INTO settings (_, default_exe_dir, downloads_dir, anim_compress_covers,"
        "anim_compress_previews) VALUES (0, '/plain/dir', '{\"\": \"/empty/key\"}', 7, 0);"
        "CREATE TABLE games (id INTEGER PRIMARY KEY, version TEXT, played INTEGER);"
        "INSERT INTO games (id, version, played) VALUES (1, 'v9', 1), (2, 'v9', 0);");
    sqlite3_close(conn);

    app_t* app = app_init(dir, NULL);
    CHECK(app != NULL);
    CHECK_STR(plat_path_cstr(app->settings->default_exe_dir[PLAT_OS]), "/plain/dir");
    CHECK_STR(plat_path_cstr(app->settings->downloads_dir[PLAT_OS]), "/empty/key");
    // Unknown ones fall back to the default
    CHECK_INT(app->settings->anim_compress_covers, ANIM_COMPRESS_AV1);
    CHECK_INT(app->settings->anim_compress_previews, ANIM_COMPRESS_AV1);
    // Bool played became text finished, 1 means the current version
    game_t* game = app_find_game(app, 1);
    CHECK(game != NULL);
    CHECK_MSTR(game->finished, "v9");
    game = app_find_game(app, 2);
    CHECK(game != NULL);
    CHECK_MSTR(game->finished, "");

    // Saving writes them back keyed by OS
    app_setting_changed(app, DB_SETTINGS_COLUMN_default_exe_dir);
    app_free(app);
    conn = db_open_raw(dir);
    sqlite3_stmt* stmt;
    CHECK(
        sqlite3_prepare_v2(conn, "SELECT default_exe_dir FROM settings", -1, &stmt, NULL) ==
        SQLITE_OK);
    CHECK(sqlite3_step(stmt) == SQLITE_ROW);
    char expected[64];
    snprintf(expected, sizeof(expected), "{\"%d\":\"/plain/dir\"}", PLAT_OS);
    CHECK_STR(sqlite3_column_text(stmt, 0), expected);
    sqlite3_finalize(stmt);
    sqlite3_close(conn);

    test_temp_dir_free(dir);
}
