#define TEST_SUITE "refresh"
#include "test.h"

#include "http_server.h"

#include "app/app.h"

#include <plat/_plat_app.h>

typedef enum {
    API_OK,
    API_BAD_FAST,
    API_DOWNTIME,
} api_mode_t;

typedef struct {
    api_mode_t mode;
    int32_t port;
} api_t;

static void api_thread(
    api_t* api,
    m_string_ptr body,
    int32_t id,
    const char* version,
    const char* error) {
    m_string_printf(body, "{");
    if(error != NULL) {
        m_string_cat_printf(body, "\"INDEX_ERROR\": \"%s\"%s", error, version != NULL ? "," : "");
    }
    if(version != NULL) {
        m_string_cat_printf(
            body,
            "\"name\": \"Game %d\", \"version\": \"%s\", \"developer\": \"Dev\", "
            "\"type\": \"14\", \"status\": \"1\", \"last_updated\": \"1700000000\", "
            "\"score\": \"4.0\", \"votes\": \"10\", \"tags\": \"[]\", \"unknown_tags\": \"[]\", "
            "\"image_url\": \"http://127.0.0.1:%d/image/%d\", \"downloads\": \"[]\", "
            "\"description\": \"\", \"changelog\": \"\"",
            id,
            version,
            api->port,
            id);
    }
    m_string_cat_cstr(body, "}");
}

// Threads 1 to 3 changed: 1 has a new version, 2 is gone and 3 has an index error
static int32_t api_handler(void* ctx, const char* path, m_string_ptr body) {
    api_t* api = ctx;
    if(api->mode == API_DOWNTIME) return 200;
    if(strncmp(path, "/fast?ids=", 10) == 0) {
        if(api->mode == API_BAD_FAST) {
            m_string_set_cstr(body, "Internal error");
            return 500;
        }
        m_string_set_cstr(body, "{");
        const char* ids = path + 10;
        while(*ids != '\0') {
            char* end;
            const long id = strtol(ids, &end, 10);
            m_string_cat_printf(
                body,
                "%s\"%ld\": %d",
                ids == path + 10 ? "" : ",",
                id,
                id <= 3 ? 200 : 100);
            ids = *end == ',' ? end + 1 : end;
        }
        m_string_cat_cstr(body, "}");
        return 200;
    }
    int32_t id;
    if(sscanf(path, "/full/%d", &id) == 1) {
        if(id == 1) {
            api_thread(api, body, id, "1.1", NULL);
        } else if(id == 2) {
            api_thread(api, body, id, NULL, "THREAD_MISSING");
        } else {
            api_thread(api, body, id, "1.0", "SOME_ERROR");
        }
        return 200;
    }
    // Preview 2 is gone
    if(sscanf(path, "/preview/%d", &id) == 1) {
        if(id == 2) return 404;
        m_string_set_cstr(body, "GIF89a");
        return 200;
    }
    // Game 5's is gone
    if(sscanf(path, "/image/%d", &id) == 1) {
        if(id == 5) return 404;
        m_string_set_cstr(body, "GIF89a");
        return 200;
    }
    return 404;
}

typedef struct {
    plat_path_t* dir;
    app_t* app;
    api_t api;
    http_server_t server;
    game_t* custom;
} env_t;

static void env_init(env_t* env, api_mode_t mode) {
    env->api.mode = mode;
    http_server_init(&env->server, api_handler, &env->api);
    env->api.port = env->server.port;
    m_string_t url;
    m_string_init_printf(url, "http://127.0.0.1:%d", env->server.port);
    setenv("F95INDEXER_URL", m_string_get_cstr(url), true);
    m_string_clear(url);

    env->dir = test_temp_dir_init();
    // Covers already downloaded, so only changed games are full checked
    for(game_id_t id = 1; id <= 14; id++) {
        char name[32];
        snprintf(name, sizeof(name), APP_IMAGES_DIR_NAME "/%d/%d.gif", id, id);
        plat_path_t* path = plat_path_dup(env->dir);
        plat_path_join(path, name);
        plat_path_t* parent = plat_path_dup(path);
        plat_path_parent(parent);
        plat_path_mkdir(parent, true);
        plat_path_write_raw(path, "GIF89a", 6);
        plat_path_free(parent);
        plat_path_free(path);
    }
    env->app = app_init(env->dir, NULL);
    for(int32_t i = 0; i < 5000 && !env->app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    for(game_id_t id = 1; id <= 14; id++) {
        game_t* game = app_game_create(env->app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set_cstr(game->version, "1.0");
        m_string_set_cstr(game->developer, "Dev");
        game->type = GAME_TYPE_RENPY;
        game->status = GAME_STATUS_NORMAL;
        game->score = 4.0f;
        game->votes = 10;
        game->last_full_check = 100;
        m_string_set_cstr(game->last_check_version, PLAT_APP_VERSION);
        m_string_printf(game->image_url, "http://127.0.0.1:%d/image/%d", env->server.port, id);
    }
    // Left out of library refreshes
    (*game_ptr_dict_get(env->app->games, 13))->archived = true;
    env->app->settings->refresh_archived_games = false;
    env->custom = *game_ptr_dict_get(env->app->games, 14);
    app_game_make_custom(env->app, env->custom);
}

static bool env_wait(env_t* env) {
    for(int32_t i = 0; i < 5000 && env->app->refresh.active; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    return !env->app->refresh.active;
}

static void env_free(env_t* env) {
    app_free(env->app);
    test_temp_dir_free(env->dir);
    http_server_free(&env->server);
    unsetenv("F95INDEXER_URL");
}

static size_t count_lines(m_string_srcptr requests, const char* prefix) {
    size_t count = 0;
    const char* line = m_string_get_cstr(requests);
    while(*line != '\0') {
        if(strncmp(line, prefix, strlen(prefix)) == 0) count++;
        line = strchr(line, '\n') + 1;
    }
    return count;
}

TEST(library) {
    env_t env;
    env_init(&env, API_OK);
    app_t* app = env.app;

    const bool started = app_refresh(app, NULL, 0, 0);
    const bool again = app_refresh(app, NULL, 0, 0);
    const bool done = env_wait(&env);

    const size_t fast = count_lines(env.server.requests, "/fast");
    const size_t full = count_lines(env.server.requests, "/full");
    const bool skipped = strstr(m_string_get_cstr(env.server.requests), "13") == NULL &&
                         strstr(m_string_get_cstr(env.server.requests), "14") == NULL &&
                         strstr(m_string_get_cstr(env.server.requests), "-") == NULL;
    game_t* updated = *game_ptr_dict_get(app->games, 1);
    const bool version = m_string_equal_cstr_p(updated->version, "1.1") && updated->updated;
    const app_update_t* update = app_updates_get(app->refresh.updates, 1);
    const bool old = update != NULL && m_string_equal_cstr_p((*update)->version, "1.0");
    const size_t updates = app_updates_size(app->refresh.updates);
    const bool missing = game_id_set_get(app->refresh.missing_threads, 2) != NULL &&
                         game_id_set_size(app->refresh.missing_threads) == 1;
    m_string_t error;
    m_string_init_set(error, "SOME_ERROR");
    const game_id_set_t* errored = app_api_errors_get(app->refresh.api_errors, error);
    m_string_clear(error);
    const bool api_error = errored != NULL && game_id_set_get(*errored, 3) != NULL;
    const timestamp_t retried = (*game_ptr_dict_get(app->games, 3))->last_full_check;
    const size_t progress = app->refresh.progress;
    const size_t total = app->refresh.total;
    const uint32_t generation = app->refresh.results_generation;
    const bool saved_time = app->settings->last_successful_refresh > 0;
    const size_t msgboxes = msgbox_ptr_list_size(app->msgboxes);

    env_free(&env);
    CHECK(started);
    CHECK(!again);
    CHECK(done);
    CHECK_INT(fast, 2);
    CHECK_INT(full, 3);
    CHECK(skipped);
    CHECK(version);
    CHECK(old);
    CHECK_INT(updates, 1);
    CHECK(missing);
    CHECK(api_error);
    CHECK_INT(retried, 100);
    CHECK_INT(progress, 12);
    CHECK_INT(total, 12);
    CHECK_INT(generation, 1);
    CHECK(saved_time);
    CHECK_INT(msgboxes, 0);
}

TEST(some_games_full) {
    env_t env;
    env_init(&env, API_OK);
    app_t* app = env.app;

    // Picked games are refreshed even when archived, full checks them all
    game_t* games[] = {
        *game_ptr_dict_get(app->games, 5),
        *game_ptr_dict_get(app->games, 13),
        env.custom,
    };
    app_refresh(app, games, ARRAY_LEN(games), APP_REFRESH_FULL);
    const bool done = env_wait(&env);
    const size_t fast = count_lines(env.server.requests, "/fast?ids=5,13\n");
    const size_t full = count_lines(env.server.requests, "/full");
    const bool saved_time = app->settings->last_successful_refresh > 0;

    env_free(&env);
    CHECK(done);
    CHECK_INT(fast, 1);
    CHECK_INT(full, 2);
    CHECK(!saved_time);
}

TEST(forced) {
    env_t env;
    env_init(&env, API_OK);
    app_t* app = env.app;

    (*game_ptr_dict_get(app->games, 12))->status = GAME_STATUS_COMPLETED;
    app->settings->refresh_completed_games = false;
    app_refresh(app, NULL, 0, 0);
    const bool done = env_wait(&env);
    const size_t total = app->refresh.total;
    app_refresh(app, NULL, 0, APP_REFRESH_ARCHIVED | APP_REFRESH_COMPLETED);
    const bool forced_done = env_wait(&env);
    const size_t forced_total = app->refresh.total;
    const bool forced = count_lines(env.server.requests, "/fast?ids=11,12,13\n") == 1;

    env_free(&env);
    CHECK(done);
    CHECK_INT(total, 11);
    CHECK(forced_done);
    CHECK_INT(forced_total, 13);
    CHECK(forced);
}

static bool env_cover(env_t* env, game_id_t id) {
    return images_covers_get(env->app->images_covers, id) != NULL;
}

TEST(images) {
    env_t env;
    env_init(&env, API_OK);
    app_t* app = env.app;

    // Missing covers force a full check, gone ones are marked dead
    images_game_delete(app->images_dir, 4, true);
    images_game_delete(app->images_dir, 5, true);
    images_covers_erase(app->images_covers, 4);
    images_covers_erase(app->images_covers, 5);
    app_refresh(app, NULL, 0, 0);
    const bool done = env_wait(&env);
    const size_t full = count_lines(env.server.requests, "/full");
    const size_t images = count_lines(env.server.requests, "/image");
    const bool downloaded = env_cover(&env, 4);
    const bool dead = !env_cover(&env, 5) && m_string_equal_cstr_p(
                                                 (*game_ptr_dict_get(app->games, 5))->image_url,
                                                 "dead");
    const size_t msgboxes = msgbox_ptr_list_size(app->msgboxes);
    // Back to the watermark
    const bool idle = app->refresh.full_checks == 0 && app->refresh.fast_check_items == 0;

    env_free(&env);
    CHECK(done);
    CHECK(idle);
    CHECK_INT(full, 5);
    CHECK_INT(images, 2);
    CHECK(downloaded);
    CHECK(dead);
    CHECK_INT(msgboxes, 0);
}

// Line of the first one starting with prefix, or of the last one
static size_t find_line(m_string_srcptr requests, const char* prefix, bool last) {
    size_t found = SIZE_MAX;
    size_t index = 0;
    const char* line = m_string_get_cstr(requests);
    while(*line != '\0') {
        if(strncmp(line, prefix, strlen(prefix)) == 0) {
            found = index;
            if(!last) break;
        }
        index++;
        line = strchr(line, '\n') + 1;
    }
    return found;
}

// Within the connections of full checks like Python, where they're part of one, and not waiting
// behind the other full checks
TEST(images_connections) {
    env_t env;
    env_init(&env, API_OK);
    app_t* app = env.app;
    env.server.concurrent_delay_ms = 20;
    app->settings->max_connections = 2;
    // Fast checked at once, so they're done before full checks start
    (*game_ptr_dict_get(app->games, 11))->archived = true;
    (*game_ptr_dict_get(app->games, 12))->archived = true;

    for(game_id_t id = 6; id <= 10; id++) {
        images_game_delete(app->images_dir, id, true);
        images_covers_erase(app->images_covers, id);
    }
    app_refresh(app, NULL, 0, 0);
    const bool done = env_wait(&env);
    const size_t images = count_lines(env.server.requests, "/image");
    const size_t first_image = find_line(env.server.requests, "/image", false);
    const size_t last_full = find_line(env.server.requests, "/full", true);
    const int32_t max_active = atomic_load(&env.server.max_active);

    env_free(&env);
    CHECK(done);
    CHECK_INT(images, 5);
    CHECK(first_image < last_full);
    CHECK(max_active <= 2);
}

static bool env_wait_previews(env_t* env, game_id_t id) {
    for(int32_t i = 0; i < 5000; i++) {
        const app_previews_t* previews = app_game_previews(env->app, id);
        if(previews == NULL || !previews->loading) return previews != NULL;
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    return false;
}

TEST(previews) {
    env_t env;
    env_init(&env, API_OK);
    app_t* app = env.app;
    game_t* game = *game_ptr_dict_get(app->games, 1);
    char urls[4][64];
    snprintf(urls[0], sizeof(urls[0]), "http://127.0.0.1:%d/preview/1", env.server.port);
    snprintf(urls[1], sizeof(urls[1]), "data:image/png;base64,");
    snprintf(urls[2], sizeof(urls[2]), "http://127.0.0.1:%d/preview/2", env.server.port);
    snprintf(urls[3], sizeof(urls[3]), "http://127.0.0.1:%d/preview/3", env.server.port);
    for(size_t i = 0; i < ARRAY_LEN(urls); i++) {
        m_string_list_push_back_new(game->previews_urls);
        m_string_set_cstr(*m_string_list_back(game->previews_urls), urls[i]);
    }
    // Downloaded before
    images_preview_save(app->images_dir, 1, urls[3], "GIF89a", 6, NULL);

    app_previews_load(app, game);
    const bool loading = app_game_previews(app, 1)->loading;
    const bool loaded = env_wait_previews(&env, 1);
    const app_previews_t* previews = app_game_previews(app, 1);
    const size_t count = app_preview_ptr_array_size(previews->items);
    const app_preview_t* first = *app_preview_ptr_array_cget(previews->items, 0);
    const app_preview_t* dead = *app_preview_ptr_array_cget(previews->items, 1);
    const app_preview_t* found = *app_preview_ptr_array_cget(previews->items, 2);
    const bool downloaded = !m_string_empty_p(first->file) && m_string_empty_p(first->error);
    const bool gone = m_string_empty_p(dead->file) &&
                      m_string_equal_cstr_p(
                          dead->error,
                          "This image link cannot be reached anymore!");
    const bool kept = !m_string_empty_p(found->file);
    plat_path_t* path = app_game_preview_path(app, 1, 0);
    const bool on_disk = path != NULL && plat_path_is_file(path);
    if(path != NULL) {
        plat_path_free(path);
    }
    const bool no_path = app_game_preview_path(app, 1, 1) == NULL;
    const size_t requests = count_lines(env.server.requests, "/preview");
    const size_t msgboxes = msgbox_ptr_list_size(app->msgboxes);

    // Loading again does nothing, unloading forgets them, even while still downloading
    app_previews_load(app, game);
    const size_t requests_again = count_lines(env.server.requests, "/preview");
    app_previews_unload(app, 1);
    const bool unloaded = app_game_previews(app, 1) == NULL;
    images_game_delete(app->images_dir, 1, false);
    app_previews_load(app, game);
    for(int32_t i = 0; i < 5000 && app->images_previews_downloads == 0; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    app_previews_unload(app, 1);
    for(int32_t i = 0; i < 5000 && app->images_previews_downloads > 0; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    const size_t downloads = app->images_previews_downloads;

    // Deleting the game unloads them
    app_previews_load(app, game);
    app_game_delete(app, game);
    const bool deleted = app_game_previews(app, 1) == NULL;

    env_free(&env);
    CHECK(loading);
    CHECK(loaded);
    // Only http ones like Python
    CHECK_INT(count, 3);
    CHECK(downloaded);
    CHECK(gone);
    CHECK(kept);
    CHECK(on_disk);
    CHECK(no_path);
    CHECK_INT(requests, 2);
    CHECK_INT(requests_again, 2);
    CHECK_INT(msgboxes, 0);
    CHECK(unloaded);
    CHECK_INT(downloads, 0);
    CHECK(deleted);
}

static void check_fails(api_mode_t mode, const char* title) {
    env_t env;
    env_init(&env, mode);
    app_t* app = env.app;

    app_refresh(app, NULL, 0, 0);
    const bool done = env_wait(&env);
    msgbox_t* msgbox = app_msgbox_pop(app);
    const bool shown = msgbox != NULL && m_string_equal_cstr_p(msgbox->title, title);
    if(msgbox != NULL) {
        msgbox_free(msgbox);
    }
    const bool only_one = app_msgbox_pop(app) == NULL;
    const uint32_t generation = app->refresh.results_generation;
    const bool saved_time = app->settings->last_successful_refresh > 0;

    env_free(&env);
    CHECK(done);
    CHECK(shown);
    CHECK(only_one);
    CHECK_INT(generation, 0);
    CHECK(!saved_time);
}

TEST(bad_fast_check) {
    check_fails(API_BAD_FAST, "Fast check error");
}

TEST(downtime) {
    check_fails(API_DOWNTIME, "Server downtime");
}

TEST(cancel_and_quit) {
    env_t env;
    env_init(&env, API_OK);
    app_t* app = env.app;

    // Cancelled refreshes have no results
    app_refresh(app, NULL, 0, 0);
    app_refresh_cancel(app);
    const bool done = env_wait(&env);
    const uint32_t generation = app->refresh.results_generation;
    const size_t msgboxes = msgbox_ptr_list_size(app->msgboxes);

    // Updates already found are kept, the rest is dropped
    app_refresh(app, NULL, 0, 0);
    app_update_t* update = app_updates_safe_get(app->refresh.pending_updates, 5);
    m_string_set_cstr((*update)->version, "0.9");
    m_string_t error;
    m_string_init_set(error, "LEAKED_ERROR");
    game_id_set_push(*app_api_errors_safe_get(app->refresh.pending_api_errors, error), 6);
    game_id_set_push(app->refresh.pending_missing_threads, 7);
    app_refresh_cancel(app);
    const bool cancelled_done = env_wait(&env);
    const uint32_t cancelled_generation = app->refresh.results_generation;
    const uint32_t updates_generation = app->refresh.updates_generation;
    const bool kept = app_updates_get(app->refresh.updates, 5) != NULL;

    // Nothing from it in the next one
    app_refresh(app, NULL, 0, 0);
    const bool next_done = env_wait(&env);
    const bool dropped = app_api_errors_get(app->refresh.api_errors, error) == NULL &&
                         game_id_set_get(app->refresh.missing_threads, 7) == NULL;
    m_string_clear(error);

    // Quitting while refreshing
    const bool started = app_refresh(app, NULL, 0, APP_REFRESH_FULL);
    env_free(&env);
    CHECK(done);
    CHECK_INT(generation, 0);
    CHECK_INT(msgboxes, 0);
    CHECK(cancelled_done);
    CHECK_INT(cancelled_generation, 0);
    CHECK_INT(updates_generation, 1);
    CHECK(kept);
    CHECK(next_done);
    CHECK(dropped);
    CHECK(started);
}
