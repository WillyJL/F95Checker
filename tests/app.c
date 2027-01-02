#define TEST_SUITE "app"
#include "test.h"

#include "app/_app.h"
#include "game/exe.h"
#include "images/decode.h"
#include "images/layout.h"

#include <basis/basisu/zstd/zstd.h>

typedef struct {
    plat_path_t* dir;
    app_t* app;
} fixture_t;

static void fixture_init(fixture_t* f) {
    f->dir = test_temp_dir_init();
    f->app = app_init(f->dir, NULL);
    plat_assert(f->app != NULL);
    f->app->open_util = "true";
    // Never the real integrated browser
    f->app->webview_exe = "true";
    // Never the real port, a real instance may be running
    f->app->rpc_port = 0;
    // Never real desktop notifications
    f->app->notify_bus = "";
}

// Everything checked after this came back from the db
static void fixture_reopen(fixture_t* f) {
    app_free(f->app);
    f->app = app_init(f->dir, NULL);
    plat_assert(f->app != NULL);
}

static void fixture_free(fixture_t* f) {
    app_free(f->app);
    test_temp_dir_free(f->dir);
}

static tab_ptr fixture_tab(fixture_t* f, tab_id_t id) {
    for each(tab_t*, tab, tab_list_t, f->app->tabs) {
        if((*tab)->id == id) return *tab;
    }
    return NULL;
}

static label_ptr fixture_label(fixture_t* f, label_id_t id) {
    for each(label_t*, label, label_list_t, f->app->labels) {
        if((*label)->id == id) return *label;
    }
    return NULL;
}

static game_t* fixture_game(fixture_t* f, game_id_t id) {
    game_ptr* game = game_ptr_dict_get(f->app->games, id);
    return game != NULL ? *game : NULL;
}

// Tab ids in list order, checking positions match along the way
static const char* fixture_tab_ids(fixture_t* f) {
    static char buf[256];
    buf[0] = '\0';
    int32_t position = 0;
    for each(tab_t*, tab, tab_list_t, f->app->tabs) {
        if((*tab)->position != position++) return "<bad position>";
        const size_t len = strlen(buf);
        snprintf(&buf[len], sizeof(buf) - len, "%s%d", len ? "," : "", (*tab)->id);
    }
    return buf;
}

TEST(tab_create) {
    fixture_t f;
    fixture_init(&f);
    const uint32_t generation = f.app->games_generation;

    tab_ptr a = app_tab_create(f.app);
    tab_ptr b = app_tab_create(f.app);
    tab_ptr c = app_tab_create(f.app);
    CHECK(a->id != b->id && b->id != c->id && a->id != c->id);
    CHECK_MSTR(a->name, TAB_DEF_NAME);
    CHECK(f.app->games_generation != generation);

    char expected[64];
    snprintf(expected, sizeof(expected), "%d,%d,%d", a->id, b->id, c->id);
    CHECK_STR(fixture_tab_ids(&f), expected);
    fixture_reopen(&f);
    CHECK_STR(fixture_tab_ids(&f), expected);

    fixture_free(&f);
}

TEST(tab_move_after) {
    fixture_t f;
    fixture_init(&f);
    const tab_id_t a = app_tab_create(f.app)->id;
    const tab_id_t b = app_tab_create(f.app)->id;
    const tab_id_t c = app_tab_create(f.app)->id;

    app_tab_move_after(f.app, fixture_tab(&f, a), fixture_tab(&f, c));
    char expected[64];
    snprintf(expected, sizeof(expected), "%d,%d,%d", b, c, a);
    CHECK_STR(fixture_tab_ids(&f), expected);
    fixture_reopen(&f);
    CHECK_STR(fixture_tab_ids(&f), expected);

    app_tab_move_after(f.app, fixture_tab(&f, a), fixture_tab(&f, b));
    snprintf(expected, sizeof(expected), "%d,%d,%d", b, a, c);
    CHECK_STR(fixture_tab_ids(&f), expected);
    fixture_reopen(&f);
    CHECK_STR(fixture_tab_ids(&f), expected);

    fixture_free(&f);
}

TEST(tab_delete) {
    fixture_t f;
    fixture_init(&f);
    const tab_id_t a = app_tab_create(f.app)->id;
    const tab_id_t b = app_tab_create(f.app)->id;
    const tab_id_t c = app_tab_create(f.app)->id;
    game_t* in_b = app_game_create(f.app, 1);
    game_t* in_c = app_game_create(f.app, 2);
    in_b->tab = fixture_tab(&f, b);
    app_game_changed(f.app, in_b, DB_GAMES_COLUMN_tab);
    in_c->tab = fixture_tab(&f, c);
    app_game_changed(f.app, in_c, DB_GAMES_COLUMN_tab);
    f.app->settings->display_tab = fixture_tab(&f, b);
    app_setting_changed(f.app, DB_SETTINGS_COLUMN_display_tab);

    const uint32_t generation = f.app->games_generation;
    app_tab_delete(f.app, fixture_tab(&f, b));
    CHECK(f.app->games_generation != generation);
    CHECK(fixture_tab(&f, b) == NULL);
    CHECK(in_b->tab == NULL);
    CHECK(in_c->tab == fixture_tab(&f, c));
    CHECK(f.app->settings->display_tab == NULL);

    fixture_reopen(&f);
    char expected[64];
    snprintf(expected, sizeof(expected), "%d,%d", a, c);
    CHECK_STR(fixture_tab_ids(&f), expected);
    CHECK(fixture_game(&f, 1)->tab == NULL);
    CHECK(fixture_game(&f, 2)->tab == fixture_tab(&f, c));
    CHECK(f.app->settings->display_tab == NULL);

    fixture_free(&f);
}

// Label ids in list order, checking positions match along the way
static const char* fixture_label_ids(fixture_t* f) {
    static char buf[256];
    buf[0] = '\0';
    int32_t position = 0;
    for each(label_t*, label, label_list_t, f->app->labels) {
        if((*label)->position != position++) return "<bad position>";
        const size_t len = strlen(buf);
        snprintf(&buf[len], sizeof(buf) - len, "%s%d", len ? "," : "", (*label)->id);
    }
    return buf;
}

TEST(default_downloads_dir) {
#if PLAT_OS == PLAT_OS_WINDOWS
    const char* var = "USERPROFILE";
#else
    const char* var = "HOME";
#endif
    char* old = getenv(var) != NULL ? strdup(getenv(var)) : NULL;
    setenv(var, "/some/home", 1);
    plat_path_t* path = app_default_downloads_dir();
    m_string_t downloads;
    m_string_init_set(downloads, plat_path_cstr(path));
    plat_path_free(path);
    if(old != NULL) {
        setenv(var, old, 1);
        free(old);
    } else {
        unsetenv(var);
    }
    CHECK_MSTR(downloads, "/some/home/Downloads");
    m_string_clear(downloads);
}

TEST(browser_extensions_dir) {
    plat_path_t* dir = app_browser_extensions_dir();
    CHECK(dir != NULL);
    plat_path_t* expected = plat_path_init_self();
    plat_path_parent(expected);
    plat_path_join(expected, "browser");
    CHECK_STR(plat_path_cstr(dir), plat_path_cstr(expected));
    // The build puts them where the app looks, like the package does
    plat_path_t* chrome = plat_path_dup(dir);
    plat_path_join(chrome, "chrome.zip");
    plat_path_t* firefox = plat_path_dup(dir);
    plat_path_join(firefox, "firefox.zip");
    CHECK(plat_path_is_file(chrome));
    CHECK(plat_path_is_file(firefox));
    plat_path_free(firefox);
    plat_path_free(chrome);
    plat_path_free(expected);
    plat_path_free(dir);
}

TEST(webview_exe) {
    fixture_t f;
    fixture_init(&f);
    f.app->webview_exe = NULL;
    plat_path_t* exe = app_webview_exe(f.app);
    CHECK(exe != NULL);
    plat_path_t* expected = plat_path_init_self();
    plat_path_parent(expected);
    plat_path_join(expected, "webview");
    plat_path_join(expected, "F95Checker-webview");
    CHECK_STR(plat_path_cstr(exe), plat_path_cstr(expected));
#ifdef TEST_WEBVIEW_EXE
    // The build puts it where the app looks, like the package does
    CHECK_STR(plat_path_cstr(exe), TEST_WEBVIEW_EXE);
#endif
    plat_path_free(expected);
    plat_path_free(exe);

    f.app->webview_exe = "/some/webview";
    exe = app_webview_exe(f.app);
    CHECK_STR(plat_path_cstr(exe), "/some/webview");
    plat_path_free(exe);
    f.app->webview_exe = "true";
    fixture_free(&f);
}

TEST(cookies_clear) {
    fixture_t f;
    fixture_init(&f);
    m_string_t key, value;
    m_string_init_set(key, "xf_user");
    m_string_init_set(value, "abc");
    cookie_dict_set_at(f.app->cookies, key, value);
    db_save_cookies(f.app->db, f.app->cookies);
    m_string_clear(key);
    m_string_clear(value);
    fixture_reopen(&f);
    const size_t before = cookie_dict_size(f.app->cookies);

    app_cookies_clear(f.app);
    const size_t cleared = cookie_dict_size(f.app->cookies);
    fixture_reopen(&f);
    const size_t after = cookie_dict_size(f.app->cookies);

    fixture_free(&f);
    CHECK_INT(before, 1);
    CHECK_INT(cleared, 0);
    CHECK_INT(after, 0);
}

TEST(label_move_after) {
    fixture_t f;
    fixture_init(&f);
    const label_id_t a = app_label_create(f.app)->id;
    const label_id_t b = app_label_create(f.app)->id;
    const label_id_t c = app_label_create(f.app)->id;
    game_t* game = app_game_create(f.app, 1);
    label_ptr_list_push_back(game->labels, fixture_label(&f, a));
    label_ptr_list_push_back(game->labels, fixture_label(&f, c));
    app_game_changed(f.app, game, DB_GAMES_COLUMN_labels);

    app_label_move_after(f.app, fixture_label(&f, a), fixture_label(&f, c));
    char expected[64];
    snprintf(expected, sizeof(expected), "%d,%d,%d", b, c, a);
    CHECK_STR(fixture_label_ids(&f), expected);
    // The game's labels follow the new order
    CHECK(*label_ptr_list_front(game->labels) == fixture_label(&f, c));
    CHECK(*label_ptr_list_back(game->labels) == fixture_label(&f, a));

    fixture_reopen(&f);
    CHECK_STR(fixture_label_ids(&f), expected);
    game = fixture_game(&f, 1);
    CHECK_INT(label_ptr_list_size(game->labels), 2);
    CHECK(*label_ptr_list_front(game->labels) == fixture_label(&f, c));

    fixture_free(&f);
}

TEST(label_delete) {
    fixture_t f;
    fixture_init(&f);
    const label_id_t a = app_label_create(f.app)->id;
    const label_id_t b = app_label_create(f.app)->id;
    const label_id_t c = app_label_create(f.app)->id;
    game_t* game = app_game_create(f.app, 1);
    label_ptr_list_push_back(game->labels, fixture_label(&f, a));
    label_ptr_list_push_back(game->labels, fixture_label(&f, b));
    app_game_changed(f.app, game, DB_GAMES_COLUMN_labels);

    app_label_delete(f.app, fixture_label(&f, a));
    CHECK(fixture_label(&f, a) == NULL);
    CHECK_INT(label_ptr_list_size(game->labels), 1);
    CHECK(*label_ptr_list_front(game->labels) == fixture_label(&f, b));
    CHECK_INT(fixture_label(&f, b)->position, 0);
    CHECK_INT(fixture_label(&f, c)->position, 1);

    fixture_reopen(&f);
    CHECK_INT(label_list_size(f.app->labels), 2);
    CHECK_INT(fixture_label(&f, b)->position, 0);
    CHECK_INT(fixture_label(&f, c)->position, 1);
    game = fixture_game(&f, 1);
    CHECK_INT(label_ptr_list_size(game->labels), 1);
    CHECK(*label_ptr_list_front(game->labels) == fixture_label(&f, b));

    fixture_free(&f);
}

TEST(game_label_add_remove) {
    fixture_t f;
    fixture_init(&f);
    const label_id_t a = app_label_create(f.app)->id;
    const label_id_t b = app_label_create(f.app)->id;
    const label_id_t c = app_label_create(f.app)->id;
    game_t* game = app_game_create(f.app, 1);
    const uint32_t generation = f.app->games_generation;

    // Added out of order, kept in position order, adding twice does nothing
    app_game_label_add(f.app, game, fixture_label(&f, c));
    app_game_label_add(f.app, game, fixture_label(&f, a));
    app_game_label_add(f.app, game, fixture_label(&f, c));
    CHECK(f.app->games_generation != generation);
    CHECK_INT(label_ptr_list_size(game->labels), 2);
    CHECK(*label_ptr_list_front(game->labels) == fixture_label(&f, a));
    CHECK(*label_ptr_list_back(game->labels) == fixture_label(&f, c));
    CHECK(app_game_label_has(game, fixture_label(&f, a)));
    CHECK(!app_game_label_has(game, fixture_label(&f, b)));

    app_game_label_add(f.app, game, fixture_label(&f, b));
    app_game_label_remove(f.app, game, fixture_label(&f, a));
    app_game_label_remove(f.app, game, fixture_label(&f, a));
    CHECK_INT(label_ptr_list_size(game->labels), 2);
    CHECK(*label_ptr_list_front(game->labels) == fixture_label(&f, b));

    fixture_reopen(&f);
    game = fixture_game(&f, 1);
    CHECK_INT(label_ptr_list_size(game->labels), 2);
    CHECK(*label_ptr_list_front(game->labels) == fixture_label(&f, b));
    CHECK(*label_ptr_list_back(game->labels) == fixture_label(&f, c));

    fixture_free(&f);
}

TEST(game_create) {
    fixture_t f;
    fixture_init(&f);
    const uint32_t generation = f.app->games_generation;

    game_t* game = app_game_create(f.app, 1234);
    CHECK_INT(game->id, 1234);
    CHECK(!game->custom);
    CHECK_MSTR(game->name, "Unknown (1234)");
    CHECK_MSTR(game->url, "https://f95zone.to/threads/1234");
    CHECK(game->added_on > 0);
    CHECK_INT(game->last_updated, 0);
    CHECK_INT(game->type, GAME_TYPE_UNCHECKED);
    CHECK_INT(game->status, GAME_STATUS_UNCHECKED);
    CHECK_MSTR(game->version, "Unchecked");
    CHECK(f.app->games_generation != generation);

    // Custom games count down from -1, skipping used ids
    game = app_game_create(f.app, -1);
    CHECK_INT(game->id, -1);
    CHECK(game->custom);
    CHECK_MSTR(game->name, "Custom game (-1)");
    CHECK_MSTR(game->url, "");
    CHECK_INT(game->last_updated, datestamp_from_timestamp(game->added_on));
    CHECK_INT(app_game_create(f.app, -1)->id, -2);

    fixture_reopen(&f);
    CHECK_INT(game_ptr_dict_size(f.app->games), 3);
    CHECK(!fixture_game(&f, 1234)->custom);
    CHECK(fixture_game(&f, -1)->custom);
    CHECK(fixture_game(&f, -2)->custom);
    CHECK_INT(app_game_create(f.app, -1)->id, -3);

    fixture_free(&f);
}

TEST(games_move_to_tab) {
    fixture_t f;
    fixture_init(&f);
    const tab_id_t tab = app_tab_create(f.app)->id;
    game_t* games[] = {app_game_create(f.app, 1), app_game_create(f.app, 2)};

    app_games_move_to_tab(f.app, games, ARRAY_LEN(games), fixture_tab(&f, tab));
    CHECK(games[0]->tab == fixture_tab(&f, tab));
    CHECK(games[1]->tab == fixture_tab(&f, tab));
    app_games_move_to_tab(f.app, games, 1, NULL);
    CHECK(games[0]->tab == NULL);

    fixture_reopen(&f);
    CHECK(fixture_game(&f, 1)->tab == NULL);
    CHECK(fixture_game(&f, 2)->tab == fixture_tab(&f, tab));

    fixture_free(&f);
}

TEST(game_custom_conversion) {
    fixture_t f;
    fixture_init(&f);
    game_t* game = app_game_create(f.app, 5);
    // Gets -1, custom ids go below it
    app_game_create(f.app, -1);
    game_download_t download;
    game_download_init(download);
    game_download_list_push_back_move(game->downloads, &download);
    app_game_add_timeline_event(f.app, game, GAME_TIMELINE_EVENT_LAUNCHED, NULL);

    app_game_make_custom(f.app, game);
    const game_id_t custom_id = game->id;
    CHECK_INT(custom_id, -2);
    CHECK(game->custom);
    CHECK(game_download_list_empty_p(game->downloads));
    CHECK(fixture_game(&f, 5) == NULL);
    CHECK(fixture_game(&f, -2) == game);

    // Bad urls and urls of other games are refused
    m_string_set(game->url, "https://example.com");
    const char* invalid = app_game_make_f95zone(f.app, game);
    app_game_create(f.app, 7);
    m_string_set(game->url, "https://f95zone.to/threads/other.7/");
    const char* taken = app_game_make_f95zone(f.app, game);
    CHECK(invalid != NULL);
    CHECK(taken != NULL);
    CHECK(game->custom);

    m_string_set(game->url, "https://f95zone.to/threads/game.9/");
    CHECK(app_game_make_f95zone(f.app, game) == NULL);
    CHECK_INT(game->id, 9);
    CHECK(!game->custom);
    CHECK_INT(game->status, GAME_STATUS_UNCHECKED);

    // The timeline moves with it
    fixture_reopen(&f);
    game = fixture_game(&f, 9);
    CHECK(game != NULL && !game->custom);
    CHECK(fixture_game(&f, custom_id) == NULL);
    CHECK_INT(game_timeline_event_list_size(game->timeline_events), 1);

    fixture_free(&f);
}

TEST(game_create_custom) {
    fixture_t f;
    fixture_init(&f);
    app_game_create(f.app, 3);
    f.app->settings->mark_installed_after_add = true;
    game_t* game = app_game_create_custom(f.app);
    CHECK_INT(game->id, -1);
    CHECK(game->custom);
    CHECK(m_string_equal_p(game->installed, game->version));
    CHECK(app_game_create_custom(f.app)->id == -2);
    fixture_free(&f);
}

TEST(game_delete) {
    fixture_t f;
    fixture_init(&f);
    game_t* a = app_game_create(f.app, 1);
    game_t* b = app_game_create(f.app, 2);
    game_ptr_array_push_back(f.app->settings->manual_sort_list, a);
    game_ptr_array_push_back(f.app->settings->manual_sort_list, b);
    app_setting_changed(f.app, DB_SETTINGS_COLUMN_manual_sort_list);
    m_string_list_t arguments;
    m_string_list_init(arguments);
    db_create_game_timeline_event(f.app->db, a, GAME_TIMELINE_EVENT_ADDED, arguments);
    db_create_game_timeline_event(f.app->db, b, GAME_TIMELINE_EVENT_ADDED, arguments);
    m_string_list_clear(arguments);

    const uint32_t generation = f.app->games_generation;
    app_game_delete(f.app, a);
    CHECK(f.app->games_generation != generation);
    CHECK(fixture_game(&f, 1) == NULL);
    CHECK_INT(game_ptr_array_size(f.app->settings->manual_sort_list), 1);
    CHECK(*game_ptr_array_get(f.app->settings->manual_sort_list, 0) == b);

    fixture_reopen(&f);
    CHECK(fixture_game(&f, 1) == NULL);
    b = fixture_game(&f, 2);
    CHECK(b != NULL);
    CHECK_INT(game_timeline_event_list_size(b->timeline_events), 1);
    CHECK_INT(game_ptr_array_size(f.app->settings->manual_sort_list), 1);
    CHECK(*game_ptr_array_get(f.app->settings->manual_sort_list, 0) == b);

    // A new game with the same id starts clean
    a = app_game_create(f.app, 1);
    CHECK_INT(game_timeline_event_list_size(a->timeline_events), 0);
    fixture_reopen(&f);
    CHECK_INT(game_timeline_event_list_size(fixture_game(&f, 1)->timeline_events), 0);

    fixture_free(&f);
}

static bool fixture_image_exists(fixture_t* f, const char* name) {
    plat_path_t* path = plat_path_dup(f->app->images_dir);
    plat_path_join(path, name);
    const bool exists = plat_path_is_file(path);
    plat_path_free(path);
    return exists;
}

static void fixture_wait_jobs(fixture_t* f) {
    for(int32_t i = 0; i < 5000 && jobs_pending(f->app->jobs) > 0; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    plat_run_tick();
}

TEST(game_images) {
    fixture_t f;
    f.dir = test_temp_dir_init();
    // Python's layout, migrated at start
    plat_path_t* python_cover = plat_path_dup(f.dir);
    plat_path_join(python_cover, APP_IMAGES_DIR_NAME);
    plat_path_mkdir(python_cover, false);
    plat_path_join(python_cover, "5.png");
    plat_path_write_raw(python_cover, "png", 3);
    plat_path_free(python_cover);
    f.app = app_init(f.dir, NULL);
    fixture_wait_jobs(&f);
    CHECK(f.app->images_loaded);
    CHECK(fixture_image_exists(&f, "5/5.png"));

    // Follows the id
    game_t* game = app_game_create(f.app, 5);
    app_game_make_custom(f.app, game);
    CHECK(!fixture_image_exists(&f, "5/5.png"));
    CHECK(fixture_image_exists(&f, "-1/-1.png"));

    app_game_delete(f.app, game);
    fixture_wait_jobs(&f);
    CHECK(!fixture_image_exists(&f, "-1/-1.png"));

    fixture_free(&f);
}

TEST(game_set_cover) {
    fixture_t f;
    fixture_init(&f);
    fixture_wait_jobs(&f);
    game_t* game = app_game_create(f.app, 3);
    CHECK(app_game_cover_path(f.app, 3) == NULL);
    const uint32_t version = app_game_cover_version(f.app, 3);

    CHECK(app_game_set_cover(f.app, game, "GIF89a..", 8));
    CHECK(fixture_image_exists(&f, "3/3.gif"));
    plat_path_t* path = app_game_cover_path(f.app, 3);
    CHECK(path != NULL);
    plat_path_free(path);
    const uint32_t set_version = app_game_cover_version(f.app, 3);
    CHECK(set_version != version);

    app_game_set_cover(f.app, game, NULL, 0);
    CHECK(!fixture_image_exists(&f, "3/3.gif"));
    CHECK(app_game_cover_path(f.app, 3) == NULL);
    CHECK(app_game_cover_version(f.app, 3) != set_version);

    fixture_free(&f);
}

static bool fixture_set_sample_cover(fixture_t* f, game_t* game, const char* sample) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", TEST_IMAGES_DIR, sample);
    plat_path_t* file = plat_path_init(path);
    m_bstring_t data;
    m_bstring_init(data);
    bool set = plat_path_read_bytes(file, data);
    if(set) {
        const size_t size = m_bstring_size(data);
        set = app_game_set_cover(f->app, game, m_bstring_view(data, 0, size), size);
    }
    m_bstring_clear(data);
    plat_path_free(file);
    return set;
}

// Covers are compressed in the background when they change, and reloaded from the cache
TEST(cover_compress) {
    fixture_t f;
    fixture_init(&f);
    fixture_wait_jobs(&f);
    f.app->settings->tex_compress = TEX_COMPRESS_BC7;
    game_t* game = app_game_create(f.app, 3);

    CHECK(fixture_set_sample_cover(&f, game, "sample.png"));
    const uint32_t set_version = app_game_cover_version(f.app, 3);
    fixture_wait_jobs(&f);
    CHECK(fixture_image_exists(&f, "3/3.png"));
    CHECK(fixture_image_exists(&f, "3/3.bc7.ktx2"));
    CHECK(!fixture_image_exists(&f, "3/3.bc7.ktx2.tmp"));
    CHECK(app_game_cover_version(f.app, 3) != set_version);
    CHECK_INT(app_images_compressing(f.app), 0);
    CHECK(app_game_cover_error(f.app, 3) == NULL);

    // Compress replace leaves only the cache, which is then the cover
    f.app->settings->tex_compress_replace = true;
    CHECK(fixture_set_sample_cover(&f, game, "sample.jpg"));
    fixture_wait_jobs(&f);
    CHECK(!fixture_image_exists(&f, "3/3.jpeg"));
    CHECK(fixture_image_exists(&f, "3/3.bc7.ktx2"));
    plat_path_t* cover = app_game_cover_path(f.app, 3);
    CHECK(cover != NULL && strcmp(plat_path_name(cover), "3.bc7.ktx2") == 0);
    plat_path_free(cover);

    // Broken images can't be compressed, which is shown like Python
    f.app->settings->tex_compress_replace = false;
    app_game_set_cover(f.app, game, "GIF89a broken", 13);
    fixture_wait_jobs(&f);
    CHECK(app_game_cover_error(f.app, 3) != NULL);

    // Switching format compresses them all again
    CHECK(fixture_set_sample_cover(&f, game, "sample.png"));
    fixture_wait_jobs(&f);
    f.app->settings->tex_compress = TEX_COMPRESS_ASTC;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(fixture_image_exists(&f, "3/3.astc.ktx2"));

    fixture_free(&f);
}

static bool fixture_cover_is(fixture_t* f, game_id_t id, const char* name) {
    plat_path_t* cover = app_game_cover_path(f->app, id);
    const bool is = cover != NULL && strcmp(plat_path_name(cover), name) == 0;
    if(cover != NULL) {
        plat_path_free(cover);
    }
    return is;
}

// Frames of a cover as the app decodes it, 0 if it can't
static size_t fixture_cover_frames(fixture_t* f, game_id_t id) {
    plat_path_t* cover = app_game_cover_path(f->app, id);
    if(cover == NULL) return 0;
    m_string_t error;
    m_string_init(error);
    images_frames_t frames;
    size_t count = 0;
    if(images_decode(plat_path_cstr(cover), true, NULL, &frames, error)) {
        count = frames.count;
        images_frames_free(&frames);
    }
    m_string_clear(error);
    plat_path_free(cover);
    return count;
}

// Animated covers are replaced by AVIFs by default, still ones are left alone
TEST(cover_av1) {
    fixture_t f;
    fixture_init(&f);
    fixture_wait_jobs(&f);
    CHECK_INT(f.app->settings->anim_compress_covers, ANIM_COMPRESS_AV1);
    game_t* game = app_game_create(f.app, 3);
    game_t* still = app_game_create(f.app, 4);

    CHECK(fixture_set_sample_cover(&f, game, "rgbrgb.gif"));
    CHECK(fixture_set_sample_cover(&f, still, "sample.png"));
    const uint32_t set_version = app_game_cover_version(f.app, 3);
    fixture_wait_jobs(&f);
    CHECK(fixture_image_exists(&f, "3/3.avif"));
    CHECK(!fixture_image_exists(&f, "3/3.gif"));
    CHECK(!fixture_image_exists(&f, "3/3.avif.tmp"));
    CHECK(fixture_cover_is(&f, 3, "3.avif"));
    CHECK(fixture_cover_frames(&f, 3) > 1);
    CHECK(app_game_cover_version(f.app, 3) != set_version);
    CHECK(app_game_cover_error(f.app, 3) == NULL);
    CHECK(fixture_cover_is(&f, 4, "4.png"));
    CHECK_INT(app_images_compressing(f.app), 0);

    // Still covers only get texture caches when enabled for them
    f.app->settings->tex_compress = TEX_COMPRESS_BC7;
    f.app->settings->tex_compress_covers = false;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(!fixture_image_exists(&f, "4/4.bc7.ktx2"));
    f.app->settings->tex_compress_covers = true;

    // Animations don't get texture caches unless they're compressed as textures too
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(!fixture_image_exists(&f, "3/3.bc7.ktx2"));
    CHECK(fixture_image_exists(&f, "4/4.bc7.ktx2"));
    f.app->settings->anim_compress_covers = ANIM_COMPRESS_TEXTURE;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(fixture_image_exists(&f, "3/3.bc7.ktx2"));
    CHECK(fixture_cover_is(&f, 3, "3.avif"));

    // Single frame GIFs become still AVIFs, which get a cache like other still images
    f.app->settings->anim_compress_covers = ANIM_COMPRESS_AV1;
    CHECK(fixture_set_sample_cover(&f, game, "palette.gif"));
    fixture_wait_jobs(&f);
    CHECK(fixture_cover_is(&f, 3, "3.avif"));
    CHECK_INT(fixture_cover_frames(&f, 3), 1);
    CHECK(fixture_image_exists(&f, "3/3.bc7.ktx2"));

    // Left alone when disabled
    f.app->settings->anim_compress_covers = ANIM_COMPRESS_DISABLED;
    f.app->settings->tex_compress = TEX_COMPRESS_DISABLED;
    CHECK(fixture_set_sample_cover(&f, game, "rgbrgb.gif"));
    fixture_wait_jobs(&f);
    CHECK(fixture_cover_is(&f, 3, "3.gif"));
    CHECK(!fixture_image_exists(&f, "3/3.avif"));

    fixture_free(&f);
}

static void fixture_sample_preview(
    fixture_t* f,
    game_id_t id,
    const char* sample,
    m_string_ptr out) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", TEST_IMAGES_DIR, sample);
    plat_path_t* file = plat_path_init(path);
    size_t size;
    const void* data = plat_path_map(file, &size);
    CHECK(data != NULL);
    CHECK(images_preview_save(f->app->images_dir, id, sample, data, size, out));
    plat_path_unmap(data, size);
    plat_path_free(file);
}

static bool fixture_preview_exists(fixture_t* f, game_id_t id, const char* file, const char* ext) {
    const int stem = (int)(strrchr(file, '.') - file);
    char name[128];
    snprintf(name, sizeof(name), "previews/%d/%.*s%s", id, stem, file, ext);
    return fixture_image_exists(f, name);
}

// Previews are compressed like covers unlike Python, as textures only if enabled for them
TEST(preview_compress) {
    fixture_t f;
    fixture_init(&f);
    fixture_wait_jobs(&f);
    m_string_t gif, png;
    m_string_init(gif);
    m_string_init(png);
    fixture_sample_preview(&f, 5, "rgbrgb.gif", gif);
    fixture_sample_preview(&f, 5, "sample.png", png);
    const char* gif_file = m_string_get_cstr(gif);
    const char* png_file = m_string_get_cstr(png);

    f.app->settings->tex_compress = TEX_COMPRESS_BC7;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(fixture_preview_exists(&f, 5, gif_file, ".avif"));
    CHECK(!fixture_preview_exists(&f, 5, gif_file, ".gif"));
    CHECK(fixture_preview_exists(&f, 5, png_file, ".png"));
    CHECK(!fixture_preview_exists(&f, 5, png_file, ".bc7.ktx2"));

    f.app->settings->tex_compress_previews = true;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(fixture_preview_exists(&f, 5, png_file, ".bc7.ktx2"));
    CHECK(!fixture_preview_exists(&f, 5, gif_file, ".bc7.ktx2"));

    // Animated ones follow their own animation compression, not the one of covers
    f.app->settings->tex_compress_previews = false;
    f.app->settings->anim_compress_covers = ANIM_COMPRESS_TEXTURE;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(!fixture_preview_exists(&f, 5, gif_file, ".bc7.ktx2"));
    f.app->settings->anim_compress_covers = ANIM_COMPRESS_AV1;
    f.app->settings->anim_compress_previews = ANIM_COMPRESS_TEXTURE;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(fixture_preview_exists(&f, 5, gif_file, ".bc7.ktx2"));
    CHECK(!fixture_preview_exists(&f, 5, png_file, ".bc7.ktx2.tmp"));
    f.app->settings->anim_compress_previews = ANIM_COMPRESS_AV1;

    // Preview GIFs stay as they are when their animations aren't compressed
    m_string_t kept;
    m_string_init(kept);
    f.app->settings->anim_compress_previews = ANIM_COMPRESS_DISABLED;
    fixture_sample_preview(&f, 7, "rgbrgb.gif", kept);
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    CHECK(fixture_preview_exists(&f, 7, m_string_get_cstr(kept), ".gif"));
    CHECK(!fixture_preview_exists(&f, 7, m_string_get_cstr(kept), ".avif"));
    m_string_clear(kept);
    f.app->settings->anim_compress_previews = ANIM_COMPRESS_AV1;

    // Downloaded ones are compressed right away
    m_string_t later;
    m_string_init(later);
    fixture_sample_preview(&f, 6, "rgbrgb.gif", later);
    app_images_compress_preview_first(f.app, 6, m_string_get_cstr(later));
    fixture_wait_jobs(&f);
    CHECK(fixture_preview_exists(&f, 6, m_string_get_cstr(later), ".avif"));
    CHECK_INT(app_images_compressing(f.app), 0);

    m_string_clear(later);
    m_string_clear(png);
    m_string_clear(gif);
    fixture_free(&f);
}

// Only covers without a cache in the format are counted as left to compress
TEST(compress_count) {
    fixture_t f;
    fixture_init(&f);
    fixture_wait_jobs(&f);
    for(game_id_t id = 1; id <= 3; id++) {
        CHECK(fixture_set_sample_cover(&f, app_game_create(f.app, id), "sample.png"));
    }
    fixture_wait_jobs(&f);
    plat_path_t* cache = app_game_cache_path(f.app, 2, TEX_COMPRESS_BC7);
    plat_path_write_raw(cache, "compressed", 10);
    plat_path_free(cache);

    f.app->settings->tex_compress = TEX_COMPRESS_BC7;
    app_images_compress_all(f.app);
    for(int32_t i = 0; i < 5000 && f.app->images_compress_scan != NULL; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    const size_t left = app_images_compressing(f.app);
    m_string_t text;
    m_string_init(text);
    app_status_text(f.app, text);
    const bool shown = m_string_equal_cstr_p(text, "Compressing 2 images...");
    fixture_wait_jobs(&f);
    const size_t done = app_images_compressing(f.app);

    m_string_clear(text);
    fixture_free(&f);
    CHECK_INT(left, 2);
    CHECK(shown);
    CHECK_INT(done, 0);
}

// The cover being compressed is counted once, also when shown or scanned again meanwhile
TEST(compress_count_current) {
    fixture_t f;
    fixture_init(&f);
    fixture_wait_jobs(&f);
    CHECK(fixture_set_sample_cover(&f, app_game_create(f.app, 1), "sample.png"));
    fixture_wait_jobs(&f);
    f.app->settings->tex_compress = TEX_COMPRESS_BC7;

    app_images_compress_all(f.app);
    // Shown before the scan is done, which starts compressing it
    app_images_compress_first(f.app, 1);
    const bool started = f.app->images_compress != NULL;
    app_images_compress_first(f.app, 1);
    const size_t shown_again = app_images_compressing(f.app);
    for(int32_t i = 0; i < 5000 && f.app->images_compress_scan != NULL; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    // Compressing outlasts the scan of a single cover
    const bool still_compressing = f.app->images_compress != NULL;
    const size_t scanned = app_images_compressing(f.app);
    fixture_wait_jobs(&f);
    const size_t done = app_images_compressing(f.app);

    fixture_free(&f);
    CHECK(started);
    CHECK_INT(shown_again, 1);
    CHECK(still_compressing);
    CHECK_INT(scanned, 1);
    CHECK_INT(done, 0);
}

// A 4x4 BC7 texture in Python's zstd compressed KTX
static void fixture_python_cache(plat_path_t* path) {
    uint8_t ktx[64 + 4 + 16] = {0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, '\r', '\n', 0x1A, '\n'};
    const uint32_t header[] = {0x04030201, 0, 1, 0, 0x8E8C, 0x1908, 4, 4, 0, 0, 1, 1, 0, 16};
    memcpy(ktx + 12, header, sizeof(header));
    // Mode 6, black
    ktx[68] = 0x40;
    uint8_t zst[256];
    const size_t size = ZSTD_compress(zst, sizeof(zst), ktx, sizeof(ktx), 3);
    plat_path_write_raw(path, zst, size);
}

// Python's caches that are the only copy are moved, shown, and converted to the current format
TEST(python_cache_convert) {
    fixture_t f;
    f.dir = test_temp_dir_init();
    plat_path_t* python_cache = plat_path_dup(f.dir);
    plat_path_join(python_cache, APP_IMAGES_DIR_NAME);
    plat_path_mkdir(python_cache, false);
    plat_path_join(python_cache, "7.bc7.ktx.zst");
    fixture_python_cache(python_cache);
    plat_path_free(python_cache);
    f.app = app_init(f.dir, NULL);
    fixture_wait_jobs(&f);
    plat_path_t* cover = app_game_cover_path(f.app, 7);
    const bool moved = cover != NULL && strcmp(plat_path_name(cover), "7.bc7.ktx.zst") == 0 &&
                       fixture_image_exists(&f, "7/7.bc7.ktx.zst");
    if(cover != NULL) {
        plat_path_free(cover);
    }

    f.app->settings->tex_compress = TEX_COMPRESS_ASTC;
    app_images_compress_all(f.app);
    fixture_wait_jobs(&f);
    cover = app_game_cover_path(f.app, 7);
    const bool converted = cover != NULL && strcmp(plat_path_name(cover), "7.astc.ktx2") == 0 &&
                           fixture_image_exists(&f, "7/7.astc.ktx2");
    if(cover != NULL) {
        plat_path_free(cover);
    }
    const bool removed = !fixture_image_exists(&f, "7/7.bc7.ktx.zst");
    const bool no_error = app_game_cover_error(f.app, 7) == NULL;

    fixture_free(&f);
    CHECK(moved);
    CHECK(converted);
    CHECK(removed);
    CHECK(no_error);
}

TEST(status_text) {
    fixture_t f;
    fixture_init(&f);
    fixture_wait_jobs(&f);
    m_string_t text;
    m_string_init(text);
    const bool idle = app_status_text(f.app, text);
    f.app->refresh.notifs_running = true;
    app_status_text(f.app, text);
    const bool notifs = m_string_equal_cstr_p(text, "Checking notifications...");

    // In Python's order of importance
    f.app->refresh.fast_check_items = 1;
    app_status_text(f.app, text);
    const bool fast = m_string_equal_cstr_p(text, "Validating 1 cached item...");
    f.app->refresh.full_checks = 2;
    app_status_text(f.app, text);
    const bool full = m_string_equal_cstr_p(text, "Fetching 2 full threads...");
    app_image_download_ptr_array_push_back(f.app->refresh.downloads, NULL);
    app_status_text(f.app, text);
    const bool downloads = m_string_equal_cstr_p(text, "Downloading 1 image...");
    // Previews count too, like Python
    f.app->images_previews_downloads = 2;
    app_status_text(f.app, text);
    const bool previews = m_string_equal_cstr_p(text, "Downloading 3 images...");
    f.app->images_previews_downloads = 0;
    app_image_download_ptr_array_reset(f.app->refresh.downloads);
    f.app->refresh.full_checks = 0;
    f.app->refresh.fast_check_items = 0;
    f.app->refresh.notifs_running = false;

    m_string_clear(text);
    fixture_free(&f);
    CHECK(!idle);
    CHECK(notifs);
    CHECK(fast);
    CHECK(full);
    CHECK(downloads);
    CHECK(previews);
}

TEST(game_timeline_event) {
    fixture_t f;
    fixture_init(&f);
    game_t* game = app_game_create(f.app, 1);
    app_game_add_timeline_event(f.app, game, GAME_TIMELINE_EVENT_RECHECK_USER_REQ, NULL);
    m_string_list_t arguments;
    m_string_list_init(arguments);
    m_string_set(*m_string_list_push_back_new(arguments), "1.0");
    app_game_add_timeline_event(f.app, game, GAME_TIMELINE_EVENT_FINISHED, arguments);
    m_string_list_clear(arguments);
    CHECK_INT(game_timeline_event_list_size(game->timeline_events), 2);

    fixture_reopen(&f);
    game = fixture_game(&f, 1);
    CHECK_INT(game_timeline_event_list_size(game->timeline_events), 2);
    bool found = false;
    for each(game_timeline_event_t*, event, game_timeline_event_list_t, game->timeline_events) {
        if((*event)->type != GAME_TIMELINE_EVENT_FINISHED) continue;
        found = m_string_list_size((*event)->arguments) == 1 &&
                m_string_equal_cstr_p(*m_string_list_front((*event)->arguments), "1.0");
    }
    CHECK(found);

    fixture_free(&f);
}

// Saves are async and batched, so lots of them in a burst must all land in order
TEST(save_burst) {
    fixture_t f;
    fixture_init(&f);
    game_t* game = app_game_create(f.app, 1);
    for(int32_t i = 1; i <= 20000; i++) {
        game->votes = i;
        app_game_changed(f.app, game, DB_GAMES_COLUMN_votes);
        m_string_printf(game->notes, "note %d", i);
        app_game_changed(f.app, game, DB_GAMES_COLUMN_notes);
    }

    fixture_reopen(&f);
    game = fixture_game(&f, 1);
    CHECK_INT(game->votes, 20000);
    CHECK_MSTR(game->notes, "note 20000");

    fixture_free(&f);
}

TEST(msgbox_queue) {
    plat_path_t* dir = test_temp_dir_init();
    app_t* app = app_init(dir, NULL);
    app_msgbox_push(app, msgbox_init(MSGBOX_LEVEL_INFO, "First", ""));
    app_msgbox_push(app, msgbox_init(MSGBOX_LEVEL_ERROR, "Second", ""));
    app_msgbox_push(app, msgbox_init(MSGBOX_LEVEL_WARN, "Never shown", ""));

    msgbox_t* first = app_msgbox_pop(app);
    msgbox_t* second = app_msgbox_pop(app);
    CHECK_MSTR(first->title, "First");
    CHECK_MSTR(second->title, "Second");
    CHECK_INT(second->level, MSGBOX_LEVEL_ERROR);
    msgbox_free(first);
    msgbox_free(second);
    app_free(app);
    test_temp_dir_free(dir);
}

static void proxy_setting_done(void* ctx, net_response_t* response) {
    m_string_set(*(m_string_t*)ctx, response->error_message);
}

TEST(proxy_setting_applies) {
    fixture_t f;
    fixture_init(&f);
    m_string_t message;
    m_string_init(message);
    f.app->settings->proxy_type = PROXY_TYPE_SOCKS5;
    app_setting_changed(f.app, DB_SETTINGS_COLUMN_proxy_type);
    // Also when loaded from the db
    for(int32_t i = 0; i < 2; i++) {
        m_string_reset(message);
        net_submit(
            f.app->net,
            &(net_request_params_t){
                .url = "http://127.0.0.1:1/",
                .done = proxy_setting_done,
                .ctx = &message,
            });
        while(net_pending(f.app->net) > 0) {
            plat_run_tick();
        }
        CHECK_MSTR(message, "Proxy host is not set");
        fixture_reopen(&f);
    }
    m_string_clear(message);
    fixture_free(&f);
}

TEST(games_add_threads) {
    fixture_t f;
    fixture_init(&f);
    game_t* existing = app_game_create(f.app, 5);
    m_string_set(existing->name, "Existing");

    f95zone_thread_match_array_t threads;
    f95zone_thread_match_array_init(threads);
    f95zone_extract_thread_matches(
        "threads/new-game.1/ threads/2/ threads/new-game.1/ threads/existing.5/",
        threads);
    m_string_list_t added;
    m_string_list_init(added);
    m_string_list_t dupes;
    m_string_list_init(dupes);
    app_games_add_threads(f.app, threads, added, dupes);
    f95zone_thread_match_array_clear(threads);

    // Duplicates in the same text are only added once
    CHECK_INT(m_string_list_size(added), 2);
    CHECK_MSTR(*m_string_list_front(added), "new-game");
    CHECK_MSTR(*m_string_list_back(added), "Unknown (2)");
    CHECK_INT(m_string_list_size(dupes), 1);
    CHECK_MSTR(*m_string_list_front(dupes), "Existing");

    msgbox_t* msgbox = app_games_added_msgbox(added, dupes);
    CHECK_INT(msgbox->level, MSGBOX_LEVEL_WARN);
    CHECK_MSTR(msgbox->title, "Duplicate games");
    CHECK_MSTR(
        msgbox->message,
        "2 new games have been added to your library.\n"
        "Make sure to refresh to grab all the game details.\n\n"
        "1 duplicate game has not been re-added.");
    CHECK_MSTR(msgbox->more, "Added:\n - new-game\n - Unknown (2)\n\nDuplicates:\n - Existing");
    msgbox_free(msgbox);
    m_string_list_clear(added);
    m_string_list_clear(dupes);

    fixture_reopen(&f);
    game_t* game = fixture_game(&f, 1);
    CHECK(game != NULL);
    CHECK_MSTR(game->name, "new-game");
    CHECK_MSTR(game->url, "https://f95zone.to/threads/1");
    CHECK(game->added_on > 0);
    CHECK(fixture_game(&f, 2) != NULL);

    fixture_free(&f);
}

TEST(games_added_msgbox_single) {
    m_string_list_t added;
    m_string_list_init(added);
    m_string_set(*m_string_list_push_back_new(added), "A");
    m_string_list_t dupes;
    m_string_list_init(dupes);
    msgbox_t* msgbox = app_games_added_msgbox(added, dupes);
    CHECK_INT(msgbox->level, MSGBOX_LEVEL_INFO);
    CHECK_MSTR(msgbox->title, "Added games");
    CHECK_MSTR(
        msgbox->message,
        "1 new game has been added to your library.\n"
        "Make sure to refresh to grab all the game details.");
    CHECK_MSTR(msgbox->more, "Added:\n - A");
    msgbox_free(msgbox);
    m_string_list_clear(added);
    m_string_list_clear(dupes);
}

TEST(imports) {
    fixture_t f;
    fixture_init(&f);
    static const char
        bookmarks[] = "<DL><p><DT><A HREF=\"https://f95zone.to/threads/a.1/\">A</A>\n"
                      "<DT><A HREF=\"https://example.com/threads/b.2/\">B</A>\n"
                      "<DT><A HREF=\"https://f95zone.to/threads/3/post-4\">C</A></DL>";
    static const char shortcut[] = "[InternetShortcut]\r\nURL=https://f95zone.to/threads/x.5/\r\n";
    const char* files[][2] = {
        {"bookmarks.html", bookmarks},
        {"empty.html", "<DL></DL>"},
        {"game.url", shortcut},
        {"other.url", "[InternetShortcut]\r\nURL=https://example.com/\r\n"},
    };
    for(size_t i = 0; i < ARRAY_LEN(files); i++) {
        plat_path_t* path = plat_path_dup(f.dir);
        plat_path_join(path, files[i][0]);
        plat_path_write_raw(path, files[i][1], strlen(files[i][1]));
        if(i < 2) {
            app_import_bookmarks(f.app, plat_path_cstr(path));
        } else {
            app_import_url_shortcut(f.app, plat_path_cstr(path));
        }
        plat_path_free(path);
        fixture_wait_jobs(&f);
    }

    m_string_t result;
    m_string_init(result);
    // Polled from the front like the gui does
    while(!app_import_list_empty_p(f.app->imports)) {
        app_import_t* import = app_import_list_front(f.app->imports);
        m_string_cat_printf(result, "%d:", (*import)->force_summary);
        for each(f95zone_thread_match_t*, match, f95zone_thread_match_array_t, (*import)->threads) {
            m_string_cat_printf(result, "[%d]", (*match)->id);
        }
        m_string_cat_cstr(result, "|");
        app_import_list_pop_front(NULL, f.app->imports);
    }
    m_string_t titles;
    m_string_init(titles);
    msgbox_t* msgbox;
    while((msgbox = app_msgbox_pop(f.app)) != NULL) {
        m_string_cat_printf(titles, "%s|", m_string_get_cstr(msgbox->title));
        msgbox_free(msgbox);
    }
    // Like Python, links to threads on other domains count too
    CHECK_MSTR(result, "1:[1][2][3]|0:[5]|");
    CHECK_MSTR(titles, "No threads|Invalid shortcut|");
    m_string_clear(result);
    m_string_clear(titles);
    fixture_free(&f);
}

TEST(game_exes) {
    fixture_t f;
    fixture_init(&f);
    plat_path_t* games_dir = plat_path_dup(f.dir);
    plat_path_join(games_dir, "Games");
    plat_path_t* exe = plat_path_dup(games_dir);
    plat_path_join(exe, "Game/game.sh");
    plat_path_t* exe_dir = plat_path_dup(exe);
    plat_path_parent(exe_dir);
    plat_path_mkdir(exe_dir, true);
    plat_path_write_raw(exe, "", 0);
    plat_path_free(exe_dir);

    game_t* game = app_game_create(f.app, 1);
    m_string_set(game->version, "1.0");
    game->updated = true;
    app_game_changed(f.app, game, DB_GAMES_COLUMN_version);

    // Absolute without a default exe dir, installs the latest version with an event
    app_game_exe_add(f.app, game, plat_path_cstr(exe));
    app_game_exe_add(f.app, game, plat_path_cstr(exe));
    app_game_exe_add(f.app, game, "Missing/game.sh");
    const size_t events = game_timeline_event_list_size(game->timeline_events);
    const bool installed = m_string_equal_cstr_p(game->installed, "1.0") && !game->updated;
    const bool valid_before = game_exe_valid(game, 0) && !game_exe_valid(game, 1);

    // Setting the default exe dir makes the one inside it relative, and the relative one valid
    // once it exists
    plat_path_set(f.app->settings->default_exe_dir[PLAT_OS], plat_path_cstr(games_dir));
    app_setting_changed(f.app, DB_SETTINGS_COLUMN_default_exe_dir);
    fixture_reopen(&f);
    game = fixture_game(&f, 1);
    m_string_t first;
    m_string_init_set(first, *m_string_list_front(game->executables));
    const bool valid_after = game_exe_valid(game, 0) && !game_exe_valid(game, 1);

    app_game_exe_remove(f.app, game, "Game/game.sh");
    app_game_exe_remove(f.app, game, "Not/there");
    fixture_reopen(&f);
    game = fixture_game(&f, 1);
    m_string_t remaining;
    m_string_init_set(remaining, *m_string_list_front(game->executables));
    const size_t remaining_count = m_string_list_size(game->executables);
    const bool remaining_invalid = !game->executables_valid;

    app_game_exes_clear(f.app, game);
    fixture_reopen(&f);
    game = fixture_game(&f, 1);
    const bool cleared = m_string_list_empty_p(game->executables) && game->executables_valid;

    plat_path_free(exe);
    plat_path_free(games_dir);
    fixture_free(&f);

    CHECK_INT(events, 1);
    CHECK(installed);
    CHECK(valid_before);
    CHECK_MSTR(first, "Game/game.sh");
    m_string_clear(first);
    CHECK(valid_after);
    CHECK_MSTR(remaining, "Missing/game.sh");
    m_string_clear(remaining);
    CHECK_INT(remaining_count, 1);
    CHECK(remaining_invalid);
    CHECK(cleared);
}

#if PLAT_OS == PLAT_OS_LINUX
TEST(start_with_system) {
    fixture_t f;
    fixture_init(&f);
    plat_path_free(f.app->autostart_path);
    f.app->autostart_path = plat_path_dup(f.dir);
    plat_path_join(f.app->autostart_path, "autostart/F95Checker.desktop");
    app_autostart_reload(f.app);
    const bool initially = f.app->start_with_system;

    const bool enabled = app_start_with_system(f.app, true);
    m_string_t content;
    m_string_init(content);
    plat_path_read_text(f.app->autostart_path, content);
    m_string_t expected;
    m_string_init_printf(
        expected,
        "[Desktop Entry]\n"
        "Name=F95Checker\n"
        "Comment=An update checker tool for (NSFW) games on the F95zone platform\n"
        "Type=Application\n"
        "Exec=%s\n"
        "\n",
        m_string_get_cstr(f.app->autostart_cmd));
    f.app->start_with_system = false;
    app_autostart_reload(f.app);
    const bool found = f.app->start_with_system;

    // Another command means it starts something else
    plat_path_write_raw(f.app->autostart_path, "[Desktop Entry]\nExec=other\n", 27);
    app_autostart_reload(f.app);
    const bool other = f.app->start_with_system;

    const bool disabled = app_start_with_system(f.app, false);
    const bool removed = !plat_path_is_file(f.app->autostart_path);
    const bool disabled_again = app_start_with_system(f.app, false);
    // The running executable
    const bool cmd = strstr(m_string_get_cstr(f.app->autostart_cmd), "/F95Checker-tests") != NULL;
    fixture_free(&f);

    CHECK(!initially);
    CHECK(enabled);
    CHECK_STR(m_string_get_cstr(content), m_string_get_cstr(expected));
    CHECK(found);
    CHECK(!other);
    CHECK(disabled);
    CHECK(removed);
    CHECK(disabled_again);
    CHECK(cmd);
    m_string_clear(content);
    m_string_clear(expected);
}
#endif

#if PLAT_OS != PLAT_OS_WINDOWS
#include <pwd.h>
#include <sys/wait.h>
#include <unistd.h>

// Empty or unset falls back to the user's like Python, so the data dir is never relative
TEST(home_dir) {
    const char* home = getenv("HOME");
    m_string_t old_home;
    m_string_init_set_cstr(old_home, home != NULL ? home : "");
    setenv("HOME", "/test/home", 1);
    plat_path_t* set = app_home_dir();
    setenv("HOME", "", 1);
    plat_path_t* empty = app_home_dir();
    unsetenv("HOME");
    plat_path_t* unset = app_home_dir();
    if(home != NULL) {
        setenv("HOME", m_string_get_cstr(old_home), 1);
    }
    m_string_clear(old_home);
    const struct passwd* pw = getpwuid(getuid());
    const char* user_home = pw != NULL && pw->pw_dir != NULL ? pw->pw_dir : "";
    const bool set_ok = strcmp(plat_path_cstr(set), "/test/home") == 0;
    const bool empty_ok = strcmp(plat_path_cstr(empty), user_home) == 0;
    const bool unset_ok = strcmp(plat_path_cstr(unset), user_home) == 0;
    plat_path_free(set);
    plat_path_free(empty);
    plat_path_free(unset);
    CHECK(user_home[0] != '\0');
    CHECK(set_ok);
    CHECK(empty_ok);
    CHECK(unset_ok);
}

TEST(lock) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* data_dir = plat_path_dup(dir);
    plat_path_join(data_dir, "data");
    m_string_t error;
    m_string_init(error);
    app_lock_t* lock = app_lock(data_dir, NULL, error);
    const bool first_error = !m_string_empty_p(error);
    // Locks are per process, exits 0 if locked, 1 if held without an error
    const pid_t pid = fork();
    if(pid == 0) {
        _exit(app_lock(data_dir, NULL, error) != NULL ? 0 : m_string_empty_p(error) ? 1 : 2);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if(lock != NULL) app_unlock(lock);
    m_string_clear(error);
    plat_path_free(data_dir);
    test_temp_dir_free(dir);
    CHECK(lock != NULL);
    CHECK(!first_error);
    CHECK(WIFEXITED(status));
    CHECK_INT(WEXITSTATUS(status), 1);
}

// Python's lock is held by another process: refused without an error, and the data dir is free again
TEST(lock_python_held) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* data_dir = plat_path_dup(dir);
    plat_path_join(data_dir, "data");
    plat_path_t* python = plat_path_dup(dir);
    plat_path_join(python, "python.lock");
    bool held = false;
    plat_path_lock_t* python_lock = plat_path_lock(python, &held);
    // Exits 0 if refused and the data dir lock is free after, 1 if locked, 2 with an error
    const pid_t pid = fork();
    if(pid == 0) {
        m_string_t error;
        m_string_init(error);
        if(app_lock(data_dir, plat_path_cstr(python), error) != NULL) _exit(1);
        if(!m_string_empty_p(error)) _exit(2);
        // From another process, this one could lock it again even if it wasn't released
        const pid_t check = fork();
        if(check == 0) {
            plat_path_t* path = plat_path_dup(data_dir);
            plat_path_join(path, APP_LOCK_NAME);
            _exit(plat_path_lock(path, &held) != NULL ? 0 : 3);
        }
        int check_status = 0;
        waitpid(check, &check_status, 0);
        _exit(WIFEXITED(check_status) ? WEXITSTATUS(check_status) : 4);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if(python_lock != NULL) plat_path_unlock(python_lock);
    plat_path_free(python);
    plat_path_free(data_dir);
    test_temp_dir_free(dir);
    CHECK(python_lock != NULL);
    CHECK(WIFEXITED(status));
    CHECK_INT(WEXITSTATUS(status), 0);
}

// Holding both keeps Python out too
TEST(lock_python_taken) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* data_dir = plat_path_dup(dir);
    plat_path_join(data_dir, "data");
    plat_path_t* python = plat_path_dup(dir);
    plat_path_join(python, "python.lock");
    m_string_t error;
    m_string_init(error);
    app_lock_t* lock = app_lock(data_dir, plat_path_cstr(python), error);
    // Exits 1 if held, like Python finds it
    const pid_t pid = fork();
    if(pid == 0) {
        bool held = false;
        _exit(plat_path_lock(python, &held) != NULL ? 0 : held ? 1 : 2);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if(lock != NULL) app_unlock(lock);
    m_string_clear(error);
    plat_path_free(python);
    plat_path_free(data_dir);
    test_temp_dir_free(dir);
    CHECK(lock != NULL);
    CHECK(WIFEXITED(status));
    CHECK_INT(WEXITSTATUS(status), 1);
}

// Another user's lock file can't be opened, which only skips it
TEST(lock_python_unopenable) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* data_dir = plat_path_dup(dir);
    plat_path_join(data_dir, "data");
    plat_path_t* python = plat_path_dup(dir);
    plat_path_join(python, "python.lock");
    plat_path_mkdir(python, false);
    m_string_t error;
    m_string_init(error);
    app_lock_t* lock = app_lock(data_dir, plat_path_cstr(python), error);
    const bool no_error = m_string_empty_p(error);
    if(lock != NULL) app_unlock(lock);
    m_string_clear(error);
    plat_path_free(python);
    plat_path_free(data_dir);
    test_temp_dir_free(dir);
    CHECK(lock != NULL);
    CHECK(no_error);
}

TEST(lock_error) {
    plat_path_t* dir = test_temp_dir_init();
    // Under a file, so the data dir can't be created
    plat_path_t* file = plat_path_dup(dir);
    plat_path_join(file, "file");
    plat_path_write_raw(file, "", 0);
    plat_path_t* data_dir = plat_path_dup(file);
    plat_path_join(data_dir, "data");
    m_string_t error;
    m_string_init(error);
    app_lock_t* lock = app_lock(data_dir, NULL, error);
    const bool mentions_dir = strstr(m_string_get_cstr(error), plat_path_cstr(data_dir)) != NULL;
    m_string_clear(error);
    plat_path_free(data_dir);
    plat_path_free(file);
    test_temp_dir_free(dir);
    CHECK(lock == NULL);
    CHECK(mentions_dir);
}

TEST(lock_error_file) {
    plat_path_t* dir = test_temp_dir_init();
    // A folder where the lock file should be, so it can't be opened
    plat_path_t* lock_path = plat_path_dup(dir);
    plat_path_join(lock_path, APP_LOCK_NAME);
    plat_path_mkdir(lock_path, false);
    m_string_t error;
    m_string_init(error);
    app_lock_t* lock = app_lock(dir, NULL, error);
    const bool mentions_lock = strstr(m_string_get_cstr(error), plat_path_cstr(lock_path)) != NULL;
    m_string_clear(error);
    plat_path_free(lock_path);
    test_temp_dir_free(dir);
    CHECK(lock == NULL);
    CHECK(mentions_lock);
}
#endif

TEST(data_dir_without_home) {
    m_string_t error;
    m_string_init(error);
    plat_path_t* none = app_data_dir_in(plat_path_init(""), error);
    const bool explained = strstr(m_string_get_cstr(error), "home folder") != NULL;
    m_string_reset(error);
    plat_path_t* dir = app_data_dir_in(plat_path_init("/test/home"), error);
    const bool no_error = m_string_empty_p(error);
    const bool in_home = dir != NULL && strncmp(plat_path_cstr(dir), "/test/home", 10) == 0 &&
                         strlen(plat_path_cstr(dir)) > 10;
    m_string_clear(error);
    if(dir != NULL) plat_path_free(dir);
    CHECK(none == NULL);
    CHECK(explained);
    CHECK(no_error);
    CHECK(in_home);
}
