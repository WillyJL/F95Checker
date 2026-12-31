#include "_app.h"

#include "f95indexer/f95indexer.h"
#include "game/check.h"

#include <plat/_plat_app.h>

#define PFX "Refresh"

// Python waits up to 10 minutes for fast checks, the API answers them once it has checked them all
#define APP_REFRESH_FAST_TIMEOUT (600)

typedef struct {
    app_t* app;
    net_request_t* request;
    game_id_array_t ids;
} app_refresh_fast_t;

typedef struct {
    app_t* app;
    net_request_t* request;
    game_id_t id;
    timestamp_t last_changed;
} app_refresh_full_t;

// Columns game_apply_thread() can change
static const db_games_column_t app_refresh_columns[] = {
    DB_GAMES_COLUMN_name,
    DB_GAMES_COLUMN_version,
    DB_GAMES_COLUMN_developer,
    DB_GAMES_COLUMN_type,
    DB_GAMES_COLUMN_status,
    DB_GAMES_COLUMN_url,
    DB_GAMES_COLUMN_last_updated,
    DB_GAMES_COLUMN_last_full_check,
    DB_GAMES_COLUMN_last_check_version,
    DB_GAMES_COLUMN_score,
    DB_GAMES_COLUMN_votes,
    DB_GAMES_COLUMN_finished,
    DB_GAMES_COLUMN_installed,
    DB_GAMES_COLUMN_updated,
    DB_GAMES_COLUMN_description,
    DB_GAMES_COLUMN_changelog,
    DB_GAMES_COLUMN_tags,
    DB_GAMES_COLUMN_unknown_tags,
    DB_GAMES_COLUMN_unknown_tags_flag,
    DB_GAMES_COLUMN_image_url,
    DB_GAMES_COLUMN_previews_urls,
    DB_GAMES_COLUMN_downloads,
    DB_GAMES_COLUMN_reviews_total,
    DB_GAMES_COLUMN_reviews,
};

void app_refresh_init(app_t* app) {
    app_refresh_t* refresh = &app->refresh;
    refresh->active = false;
    refresh->progress = 0;
    refresh->total = 0;
    refresh->library = false;
    refresh->full = false;
    refresh->failed = false;
    refresh->notifs = false;
    refresh->notifs_running = false;
    net_request_ptr_array_init(refresh->requests);
    app_image_download_ptr_array_init(refresh->downloads);
    refresh->full_checks = 0;
    refresh->fast_check_items = 0;
    refresh->fast_limit = net_limit_add(app->net, 1, 0);
    refresh->full_limit = net_limit_add(app->net, app->settings->max_connections, 0);
    app_updates_init(refresh->pending_updates);
    app_api_errors_init(refresh->pending_api_errors);
    game_id_set_init(refresh->pending_missing_threads);
    app_updates_init(refresh->updates);
    app_api_errors_init(refresh->api_errors);
    game_id_set_init(refresh->missing_threads);
    refresh->results_generation = 0;
    refresh->updates_generation = 0;
    refresh->notifs_alerts = 0;
    refresh->notifs_inbox = 0;
    refresh->notifs_generation = 0;
}

void app_refresh_free(app_t* app) {
    app_refresh_t* refresh = &app->refresh;
    plat_assert(net_request_ptr_array_empty_p(refresh->requests));
    net_request_ptr_array_clear(refresh->requests);
    plat_assert(app_image_download_ptr_array_empty_p(refresh->downloads));
    app_image_download_ptr_array_clear(refresh->downloads);
    app_updates_clear(refresh->pending_updates);
    app_api_errors_clear(refresh->pending_api_errors);
    game_id_set_clear(refresh->pending_missing_threads);
    app_updates_clear(refresh->updates);
    app_api_errors_clear(refresh->api_errors);
    game_id_set_clear(refresh->missing_threads);
}

static void app_refresh_request_done(app_t* app, net_request_t* request) {
    net_request_ptr_array_ptr requests = app->refresh.requests;
    for(size_t i = 0; i < net_request_ptr_array_size(requests); i++) {
        if(*net_request_ptr_array_get(requests, i) == request) {
            net_request_ptr_array_erase(requests, i);
            break;
        }
    }
}

void app_refresh_end(app_t* app) {
    app_refresh_t* refresh = &app->refresh;
    refresh->active = false;
    refresh->notifs = false;
    refresh->notifs_running = false;
    if(!refresh->failed && refresh->library) {
        app->settings->last_successful_refresh = time(NULL);
        app_setting_changed(app, DB_SETTINGS_COLUMN_last_successful_refresh);
    }
}

static void app_refresh_finish(app_t* app) {
    app_refresh_t* refresh = &app->refresh;
    const bool new_updates = !app_updates_empty_p(refresh->pending_updates);
    for each(const app_updates_itref_t*, update, app_updates_t, refresh->pending_updates) {
        app_updates_set_at(refresh->updates, update->key, update->value);
    }
    app_updates_reset(refresh->pending_updates);
    if(refresh->failed) {
        // Python drops them all, but the games were already changed so the updates are still shown
        app_api_errors_reset(refresh->pending_api_errors);
        game_id_set_reset(refresh->pending_missing_threads);
        if(new_updates) {
            refresh->updates_generation++;
        }
        PLAT_LOG_D(PFX, "Failed%s", new_updates ? ", showing updates" : "");
        app_refresh_end(app);
        return;
    }

    app_api_errors_move(refresh->api_errors, refresh->pending_api_errors);
    app_api_errors_init(refresh->pending_api_errors);
    game_id_set_move(refresh->missing_threads, refresh->pending_missing_threads);
    game_id_set_init(refresh->pending_missing_threads);
    // Even without results, so the popups from the last refresh are replaced
    refresh->results_generation++;
    refresh->updates_generation++;
    PLAT_LOG_D(
        PFX,
        "Done, %zu updates, %zu api errors, %zu missing threads",
        app_updates_size(refresh->updates),
        app_api_errors_size(refresh->api_errors),
        game_id_set_size(refresh->missing_threads));

    if(refresh->notifs) {
        app_notifs_run(app);
        return;
    }
    app_refresh_end(app);
}

static void app_refresh_maybe_finish(app_t* app) {
    if(app->refresh.active && !app->refresh.notifs_running &&
       net_request_ptr_array_empty_p(app->refresh.requests) &&
       app_image_download_ptr_array_empty_p(app->refresh.downloads)) {
        app_refresh_finish(app);
    }
}

// Stops the refresh at the first error, like Python, the others would likely be the same
static void app_refresh_fail(app_t* app, msgbox_t* msgbox) {
    app_refresh_t* refresh = &app->refresh;
    if(refresh->failed) {
        msgbox_free(msgbox);
        return;
    }
    refresh->failed = true;
    app_msgbox_push(app, msgbox);
    for each(net_request_t**, request, net_request_ptr_array_t, refresh->requests) {
        net_cancel(*request);
    }
    for each(app_image_download_t**, download, app_image_download_ptr_array_t, refresh->downloads) {
        app_image_download_cancel(*download);
    }
}

static void app_refresh_download_done(
    app_t* app,
    app_image_download_t* download,
    void* ctx,
    msgbox_t* error,
    bool cancelled);

static void app_refresh_download(app_t* app, game_t* game) {
    app_image_download_ptr_array_push_back(
        app->refresh.downloads,
        app_image_download(
            app,
            game->id,
            m_string_get_cstr(game->image_url),
            // Within the connections of full checks, like Python where it's part of one
            app->refresh.full_limit,
            app_refresh_download_done,
            NULL));
}

// Errors stop the refresh like Python, where the image is downloaded as part of the full check
static void app_refresh_download_done(
    app_t* app,
    app_image_download_t* download,
    void* ctx,
    msgbox_t* error,
    bool cancelled) {
    UNUSED(ctx);
    UNUSED(cancelled);
    app_image_download_ptr_array_ptr downloads = app->refresh.downloads;
    for(size_t i = 0; i < app_image_download_ptr_array_size(downloads); i++) {
        if(*app_image_download_ptr_array_get(downloads, i) == download) {
            app_image_download_ptr_array_erase(downloads, i);
            break;
        }
    }
    if(error != NULL) {
        app_refresh_fail(app, error);
    }
    app_refresh_maybe_finish(app);
}

// Error message for a response that couldn't be used, NULL if it can be parsed
static msgbox_t* app_refresh_response_error(net_response_t* response) {
    if(response->error != NET_ERROR_NONE) {
        return net_response_msgbox(response);
    }
    const f95indexer_result_t result = f95indexer_classify(response->body);
    if(result != F95INDEXER_RESULT_OK) {
        return f95indexer_result_msgbox(result);
    }
    return NULL;
}

static msgbox_t* app_refresh_bad_response(const char* title, net_response_t* response) {
    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_ERROR,
        title,
        "Something went wrong checking some of your games.\n"
        "\n"
        "Click below to see the response body.\n"
        "Please submit a bug report on F95zone or GitHub including it.");
    const size_t size = MIN(m_bstring_size(response->body), (size_t)10000);
    m_string_printf(
        msgbox->more,
        "Status: %d\nResponse body:\n%.*s",
        response->status,
        (int)size,
        size > 0 ? (const char*)m_bstring_view(response->body, 0, size) : "");
    return msgbox;
}

static void app_refresh_full_done(void* ctx, net_response_t* response) {
    app_refresh_full_t* full = ctx;
    app_t* app = full->app;
    app_refresh_t* refresh = &app->refresh;
    app_refresh_request_done(app, full->request);
    refresh->full_checks--;

    game_ptr* game_ptr = game_ptr_dict_get(app->games, full->id);
    if(response->error == NET_ERROR_CANCELLED || refresh->failed) {
        // Nothing to do
    } else if(game_ptr == NULL) {
        refresh->progress++;
    } else {
        game_t* game = *game_ptr;
        msgbox_t* error = app_refresh_response_error(response);
        f95indexer_thread_t thread;
        f95indexer_thread_init(&thread);
        if(error == NULL && !f95indexer_parse_full_check(response->body, &thread)) {
            error = app_refresh_bad_response("Full check error", response);
        }
        if(error != NULL) {
            app_refresh_fail(app, error);
        } else {
            if(thread.has_data) {
                game_check_result_t result;
                game_check_result_init(&result);
                game_apply_thread(
                    game,
                    &thread,
                    full->last_changed,
                    PLAT_APP_VERSION,
                    app_game_image_missing(app, game),
                    &result);
                for(size_t i = 0; i < ARRAY_LEN(app_refresh_columns); i++) {
                    app_game_changed(app, game, app_refresh_columns[i]);
                }
                for each(game_timeline_event_t*, event, game_timeline_event_list_t, result.events) {
                    app_game_add_timeline_event(app, game, (*event)->type, (*event)->arguments);
                }
                if(result.updated) {
                    app_update_t* update = app_updates_safe_get(refresh->pending_updates, game->id);
                    m_string_set((*update)->name, result.old_name);
                    m_string_set((*update)->version, result.old_version);
                    (*update)->status = result.old_status;
                }
                if(result.fetch_image && m_string_start_with_str_p(game->image_url, "http")) {
                    app_refresh_download(app, game);
                }
                game_check_result_clear(&result);
            }
            if(m_string_equal_cstr_p(thread.index_error, F95INDEXER_INDEX_ERROR_THREAD_MISSING)) {
                if(!game->archived) {
                    game_id_set_push(refresh->pending_missing_threads, game->id);
                }
            } else if(!m_string_empty_p(thread.index_error)) {
                game_id_set_push(
                    *app_api_errors_safe_get(refresh->pending_api_errors, thread.index_error),
                    game->id);
            }
            refresh->progress++;
        }
        f95indexer_thread_clear(&thread);
    }

    free(full);
    app_refresh_maybe_finish(app);
}

static void app_refresh_submit_full(app_t* app, game_t* game, timestamp_t last_changed) {
    app_refresh_full_t* full = malloc(sizeof(app_refresh_full_t));
    full->app = app;
    full->id = game->id;
    full->last_changed = last_changed;
    m_string_t url;
    m_string_init(url);
    f95indexer_full_check_url(game->id, last_changed, url);
    full->request = net_submit(
        app->net,
        &(net_request_params_t){
            .url = m_string_get_cstr(url),
            .timeout = app->settings->request_timeout * 2,
            .limits = {app->refresh.full_limit},
            .done = app_refresh_full_done,
            .ctx = full,
        });
    net_request_ptr_array_push_back(app->refresh.requests, full->request);
    app->refresh.full_checks++;
    m_string_clear(url);
}

static void app_refresh_fast_done(void* ctx, net_response_t* response) {
    app_refresh_fast_t* fast = ctx;
    app_t* app = fast->app;
    app_refresh_t* refresh = &app->refresh;
    app_refresh_request_done(app, fast->request);
    refresh->fast_check_items -= game_id_array_size(fast->ids);

    if(response->error != NET_ERROR_CANCELLED && !refresh->failed) {
        msgbox_t* error = app_refresh_response_error(response);
        f95indexer_last_changes_t last_changes;
        f95indexer_last_changes_init(last_changes);
        if(error == NULL && !f95indexer_parse_fast_check(response->body, last_changes)) {
            error = app_refresh_bad_response("Fast check error", response);
        }
        for each(game_id_t*, id, game_id_array_t, fast->ids) {
            if(error != NULL) break;
            game_ptr* game = game_ptr_dict_get(app->games, *id);
            if(game == NULL) {
                refresh->progress++;
                continue;
            }
            const timestamp_t* last_changed = f95indexer_last_changes_get(last_changes, *id);
            if(last_changed == NULL || *last_changed <= 0) {
                error = app_refresh_bad_response("Fast check error", response);
                m_string_cat_printf(error->message, "\n\nInvalid last change for thread %d.", *id);
                break;
            }
            if(game_needs_full_check(
                   *game,
                   *last_changed,
                   refresh->full,
                   PLAT_APP_VERSION,
                   app_game_image_missing(app, *game))) {
                app_refresh_submit_full(app, *game, *last_changed);
            } else {
                refresh->progress++;
            }
        }
        if(error != NULL) {
            app_refresh_fail(app, error);
        }
        f95indexer_last_changes_clear(last_changes);
    }

    game_id_array_clear(fast->ids);
    free(fast);
    app_refresh_maybe_finish(app);
}

static void app_refresh_submit_fast(app_t* app, app_refresh_fast_t* fast) {
    m_string_t url;
    m_string_init(url);
    f95indexer_fast_check_url(game_id_array_cget(fast->ids, 0), game_id_array_size(fast->ids), url);
    fast->request = net_submit(
        app->net,
        &(net_request_params_t){
            .url = m_string_get_cstr(url),
            .timeout = APP_REFRESH_FAST_TIMEOUT,
            .limits = {app->refresh.fast_limit},
            .done = app_refresh_fast_done,
            .ctx = fast,
        });
    net_request_ptr_array_push_back(app->refresh.requests, fast->request);
    app->refresh.fast_check_items += game_id_array_size(fast->ids);
    m_string_clear(url);
}

bool app_refresh(app_t* app, game_t* const* games, size_t count, app_refresh_flags_t flags) {
    app_refresh_t* refresh = &app->refresh;
    if(refresh->active) return false;
    refresh->active = true;
    refresh->library = count == 0;
    refresh->full = flags & APP_REFRESH_FULL;
    refresh->failed = false;
    refresh->notifs = !(flags & APP_REFRESH_NO_NOTIFS) && app->settings->check_notifs;
    refresh->notifs_running = false;
    refresh->progress = 0;
    refresh->total = refresh->notifs ? 1 : 0;
    net_limit_set(refresh->full_limit, app->settings->max_connections, 0);

    // Chunks of game ids, each one a fast check
    app_refresh_fast_t* fast = NULL;
    game_ptr_dict_it_t it;
    game_ptr_dict_it(it, app->games);
    for(size_t i = 0; refresh->library ? !game_ptr_dict_end_p(it) : i < count; i++) {
        game_t* game;
        if(refresh->library) {
            game = game_ptr_dict_cref(it)->value;
            game_ptr_dict_next(it);
            if(game_refresh_skips(
                   game,
                   app->settings->refresh_archived_games || (flags & APP_REFRESH_ARCHIVED),
                   app->settings->refresh_completed_games || (flags & APP_REFRESH_COMPLETED),
                   app_game_image_missing(app, game))) {
                continue;
            }
        } else {
            game = games[i];
            if(game->custom) continue;
        }
        if(fast == NULL) {
            fast = malloc(sizeof(app_refresh_fast_t));
            fast->app = app;
            game_id_array_init(fast->ids);
        }
        game_id_array_push_back(fast->ids, game->id);
        refresh->total++;
        if(game_id_array_size(fast->ids) == F95INDEXER_FAST_CHECK_MAX_IDS) {
            app_refresh_submit_fast(app, fast);
            fast = NULL;
        }
    }
    if(fast != NULL) {
        app_refresh_submit_fast(app, fast);
    }
    PLAT_LOG_D(
        PFX,
        "Started for %zu games%s%s",
        refresh->total - refresh->notifs,
        refresh->full ? ", full" : "",
        refresh->notifs ? ", then notifications" : "");

    // Nothing to check still finishes, like Python
    app_refresh_maybe_finish(app);
    return true;
}

void app_refresh_cancel(app_t* app) {
    // Before cancelling, requests that aren't in flight end the refresh right away
    app->refresh.failed = app->refresh.active;
    for each(net_request_t**, request, net_request_ptr_array_t, app->refresh.requests) {
        net_cancel(*request);
    }
    for each(app_image_download_t**, download, app_image_download_ptr_array_t, app->refresh.downloads) {
        app_image_download_cancel(*download);
    }
    app_f95zone_cancel_refresh(app);
}

void app_refresh_updates_clear(app_t* app) {
    app_updates_reset(app->refresh.updates);
}
