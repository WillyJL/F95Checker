#include "_app.h"

#include "images/decode.h"
#include "images/download.h"
#include "images/layout.h"

#define PFX "App"

typedef struct {
    app_t* app;
    plat_path_t* images_dir;
    game_id_t id;
    images_covers_t covers;
} app_images_job_t;

static app_images_job_t* app_images_job_init(app_t* app, game_id_t id) {
    app_images_job_t* job = malloc(sizeof(app_images_job_t));
    job->app = app;
    job->images_dir = plat_path_dup(app->images_dir);
    job->id = id;
    images_covers_init(job->covers);
    return job;
}

static void app_images_job_free(void* ctx, bool cancelled) {
    UNUSED(cancelled);
    app_images_job_t* job = ctx;
    images_covers_clear(job->covers);
    plat_path_free(job->images_dir);
    free(job);
}

static void app_images_load_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_images_job_t* load = ctx;
    images_migrate(load->images_dir);
    images_scan(load->images_dir, load->covers);
}

static void app_images_load_done(void* ctx, bool cancelled) {
    app_images_job_t* load = ctx;
    app_t* app = load->app;
    if(!cancelled) {
        // Covers set or removed meanwhile are already up to date
        for each(const images_covers_itref_t*, pair, images_covers_t, load->covers) {
            if(game_id_set_get(app->images_touched, pair->key) == NULL) {
                images_covers_set_at(app->images_covers, pair->key, pair->value);
            }
        }
        game_id_set_reset(app->images_touched);
        app->images_loaded = true;
        PLAT_LOG_D(PFX, "Found %zu covers", images_covers_size(app->images_covers));
        app_images_compress_all(app);
    }
    app_images_job_free(ctx, cancelled);
}

static void app_images_cache_init_work(job_t* job, void* ctx) {
    UNUSED(job);
    UNUSED(ctx);
    images_decode_cache_init();
}

static void app_images_cache_init_done(void* ctx, bool cancelled) {
    UNUSED(ctx);
    UNUSED(cancelled);
}

void app_images_init(app_t* app) {
    app->images_dir = plat_path_dup(app->data_dir);
    plat_path_join(app->images_dir, APP_IMAGES_DIR_NAME);
    plat_path_mkdir(app->images_dir, true);
    app->images_loaded = false;
    // Like Python's limiter for F95zone attachments
    app->images_attachments_limit = net_limit_add(app->net, 0, 500);
    images_covers_init(app->images_covers);
    game_id_set_init(app->images_touched);
    app_image_versions_init(app->images_versions);
    app->images_next_version = 0;
    app->images_compress = NULL;
    app->images_compress_scan = NULL;
    game_id_array_init(app->images_compress_queue);
    images_preview_files_init(app->images_compress_previews);
    app_image_errors_init(app->images_compress_errors);
    app_previews_init(app);
    jobs_submit(app->jobs, app_images_load_work, app_images_load_done, app_images_job_init(app, 0));
    // While the window opens, so the first covers don't wait for it
    jobs_submit(app->jobs, app_images_cache_init_work, app_images_cache_init_done, NULL);
}

void app_images_free(app_t* app) {
    app_previews_free(app);
    app_image_errors_clear(app->images_compress_errors);
    images_preview_files_clear(app->images_compress_previews);
    game_id_array_clear(app->images_compress_queue);
    app_image_versions_clear(app->images_versions);
    game_id_set_clear(app->images_touched);
    images_covers_clear(app->images_covers);
    plat_path_free(app->images_dir);
}

void app_images_touch(app_t* app, game_id_t id) {
    if(!app->images_loaded) {
        game_id_set_push(app->images_touched, id);
    }
    app_image_versions_set_at(app->images_versions, id, ++app->images_next_version);
}

// A new cover gets compressed again
static void app_images_cover_changed(app_t* app, game_id_t id) {
    app_images_touch(app, id);
    app_image_errors_erase(app->images_compress_errors, id);
    if(app->images_loaded && images_covers_get(app->images_covers, id) != NULL) {
        app_images_compress_first(app, id);
    }
}

plat_path_t* app_game_cache_path(app_t* app, game_id_t id, tex_compress_t format) {
    char name[48];
    images_cache_name(id, format, name, sizeof(name));
    plat_path_t* path = images_cover_dir(app->images_dir, id);
    plat_path_join(path, name);
    return path;
}

void app_game_cover_keep_only(app_t* app, game_id_t id, const char* name) {
    images_keep_only(app->images_dir, id, name);
    m_string_t cover;
    m_string_init_set(cover, name);
    images_covers_set_at(app->images_covers, id, cover);
    m_string_clear(cover);
}

plat_path_t* app_game_cover_path(app_t* app, game_id_t id) {
    const m_string_t* name = images_covers_get(app->images_covers, id);
    if(name == NULL) return NULL;
    plat_path_t* path = images_cover_dir(app->images_dir, id);
    plat_path_join(path, m_string_get_cstr(*name));
    return path;
}

uint32_t app_game_cover_version(app_t* app, game_id_t id) {
    const uint32_t* version = app_image_versions_get(app->images_versions, id);
    return version != NULL ? *version : 0;
}

void app_images_game_move(app_t* app, game_id_t old_id, game_id_t new_id) {
    app_previews_unload(app, old_id);
    images_game_move(app->images_dir, old_id, new_id);
    images_covers_erase(app->images_covers, new_id);
    m_string_t* cover = images_covers_get(app->images_covers, old_id);
    if(cover != NULL) {
        m_string_t name;
        m_string_init_printf(name, "%d%s", new_id, strchr(m_string_get_cstr(*cover), '.'));
        images_covers_set_at(app->images_covers, new_id, name);
        m_string_clear(name);
        images_covers_erase(app->images_covers, old_id);
    }
    app_images_touch(app, old_id);
    app_images_cover_changed(app, new_id);
}

bool app_game_image_missing(app_t* app, const game_t* game) {
    return app->images_loaded && images_covers_get(app->images_covers, game->id) == NULL;
}

static void app_images_delete_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_images_job_t* del = ctx;
    images_game_delete(del->images_dir, del->id, false);
}

void app_images_game_delete(app_t* app, game_id_t id) {
    app_previews_unload(app, id);
    images_covers_erase(app->images_covers, id);
    app_images_touch(app, id);
    jobs_submit(
        app->jobs,
        app_images_delete_work,
        app_images_job_free,
        app_images_job_init(app, id));
}

struct app_image_download_t {
    app_t* app;
    game_id_t id;
    m_string_t url;
    net_request_t* request;
    job_t* job;
    bool cancelled;
    plat_path_t* images_dir;
    m_bstring_t body;
    // Of the failed lookup, shown if the host isn't dead after all
    msgbox_t* error;
    bool dead;
    bool written;
    // Saved as the cover, or the preview of this url
    m_string_t cover;
    m_string_t preview;
    // Shared with the requests it follows up on, and started before the others waiting on it
    net_limit_t* limit;
    app_image_download_done_t done;
    void* ctx;
};

static void app_image_download_finish(app_image_download_t* download, msgbox_t* error) {
    if(download->error != NULL && download->error != error) {
        msgbox_free(download->error);
    }
    download->done(download->app, download, download->ctx, error, download->cancelled);
    m_string_clear(download->preview);
    m_string_clear(download->cover);
    m_bstring_clear(download->body);
    plat_path_free(download->images_dir);
    m_string_clear(download->url);
    free(download);
}

static void app_image_download_save_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_image_download_t* download = ctx;
    const size_t size = m_bstring_size(download->body);
    if(!m_string_empty_p(download->preview)) {
        // A gone one is left missing like Python
        download->written = size == 0 || images_preview_save(
                                             download->images_dir,
                                             download->id,
                                             m_string_get_cstr(download->preview),
                                             m_bstring_view(download->body, 0, size),
                                             size,
                                             download->cover);
        return;
    }
    download->written = images_set_cover(
        download->images_dir,
        download->id,
        size > 0 ? m_bstring_view(download->body, 0, size) : NULL,
        size,
        download->cover);
}

static void app_image_download_save_done(void* ctx, bool cancelled) {
    app_image_download_t* download = ctx;
    app_t* app = download->app;
    download->job = NULL;
    download->cancelled |= cancelled;
    msgbox_t* error = NULL;
    const bool preview = !m_string_empty_p(download->preview);
    if(!download->cancelled && preview) {
        if(!download->written) {
            error = msgbox_init(MSGBOX_LEVEL_ERROR, "Image error", "");
            m_string_printf(
                error->message,
                "Failed saving a preview of game %d to:\n%s",
                download->id,
                plat_path_cstr(download->images_dir));
        }
    } else if(!download->cancelled) {
        if(m_string_empty_p(download->cover)) {
            images_covers_erase(app->images_covers, download->id);
        } else {
            images_covers_set_at(app->images_covers, download->id, download->cover);
        }
        app_images_cover_changed(app, download->id);
        game_t** game = game_ptr_dict_get(app->games, download->id);
        if(game != NULL) {
            m_string_set((*game)->image_url, download->url);
            app_game_changed(app, *game, DB_GAMES_COLUMN_image_url);
        }
        if(!download->written) {
            error = msgbox_init(MSGBOX_LEVEL_ERROR, "Image error", "");
            m_string_printf(
                error->message,
                "Failed saving the image of game %d to:\n%s",
                download->id,
                plat_path_cstr(download->images_dir));
        }
    }
    app_image_download_finish(download, error);
}

static void app_image_download_save(app_image_download_t* download) {
    // Nothing to save it for anymore
    if(game_ptr_dict_get(download->app->games, download->id) == NULL) {
        app_image_download_finish(download, NULL);
        return;
    }
    download->job = jobs_submit(
        download->app->jobs,
        app_image_download_save_work,
        app_image_download_save_done,
        download);
}

static void app_image_download_check_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_image_download_t* download = ctx;
    download->dead = images_host_is_dead(m_string_get_cstr(download->url));
}

static void app_image_download_check_done(void* ctx, bool cancelled) {
    app_image_download_t* download = ctx;
    download->job = NULL;
    download->cancelled |= cancelled;
    if(download->cancelled) {
        app_image_download_finish(download, NULL);
    } else if(download->dead) {
        images_dead_url(download->url);
        app_image_download_save(download);
    } else {
        app_image_download_finish(download, download->error);
    }
}

static void app_image_download_submit(app_image_download_t* download);

static void app_image_download_response(void* ctx, net_response_t* response) {
    app_image_download_t* download = ctx;
    download->request = NULL;
    if(download->cancelled || response->error == NET_ERROR_CANCELLED) {
        download->cancelled = true;
        app_image_download_finish(download, NULL);
        return;
    }
    switch(images_download_next(response, download->url)) {
    case IMAGES_DOWNLOAD_SAVE:
        m_bstring_move(download->body, response->body);
        m_bstring_init(response->body);
        app_image_download_save(download);
        break;
    case IMAGES_DOWNLOAD_DEAD:
        app_image_download_save(download);
        break;
    case IMAGES_DOWNLOAD_RETRY:
        app_image_download_submit(download);
        break;
    case IMAGES_DOWNLOAD_CHECK_HOST:
        download->error = net_response_msgbox(response);
        download->job = jobs_submit(
            download->app->jobs,
            app_image_download_check_work,
            app_image_download_check_done,
            download);
        break;
    case IMAGES_DOWNLOAD_ERROR:
        if(response->error != NET_ERROR_NONE) {
            app_image_download_finish(download, net_response_msgbox(response));
        } else {
            msgbox_t* error = msgbox_init(MSGBOX_LEVEL_ERROR, "Image error", "");
            m_string_printf(
                error->message,
                "Got status %d downloading the image of game %d.",
                response->status,
                download->id);
            m_string_printf(error->more, "Requested url: %s", m_string_get_cstr(download->url));
            app_image_download_finish(download, error);
        }
        break;
    }
}

static void app_image_download_submit(app_image_download_t* download) {
    app_t* app = download->app;
    const char* url = m_string_get_cstr(download->url);
    download->request = net_submit(
        app->net,
        &(net_request_params_t){
            .url = url,
            .timeout = app->settings->request_timeout * 4,
            .no_redirects = true,
            .limits =
                {
                    images_is_attachments_url(url) ? app->images_attachments_limit : NULL,
                    download->limit,
                },
            .first = download->limit != NULL,
            .done = app_image_download_response,
            .ctx = download,
        });
}

static app_image_download_t* app_image_download_start(
    app_t* app,
    game_id_t id,
    const char* url,
    const char* preview,
    net_limit_t* limit,
    app_image_download_done_t done,
    void* ctx) {
    app_image_download_t* download = malloc(sizeof(app_image_download_t));
    download->app = app;
    download->id = id;
    m_string_init_set(download->url, url);
    download->request = NULL;
    download->job = NULL;
    download->cancelled = false;
    download->images_dir = plat_path_dup(app->images_dir);
    m_bstring_init(download->body);
    download->error = NULL;
    download->dead = false;
    download->written = false;
    m_string_init(download->cover);
    m_string_init_set_cstr(download->preview, preview);
    download->limit = limit;
    download->done = done;
    download->ctx = ctx;
    app_image_download_submit(download);
    return download;
}

app_image_download_t* app_image_download(
    app_t* app,
    game_id_t id,
    const char* url,
    net_limit_t* limit,
    app_image_download_done_t done,
    void* ctx) {
    return app_image_download_start(app, id, url, "", limit, done, ctx);
}

app_image_download_t* app_image_download_preview(
    app_t* app,
    game_id_t id,
    const char* url,
    app_image_download_done_t done,
    void* ctx) {
    return app_image_download_start(app, id, url, url, NULL, done, ctx);
}

const char* app_image_download_file(app_image_download_t* download) {
    return m_string_get_cstr(download->cover);
}

const char* app_image_download_url(app_image_download_t* download) {
    return m_string_get_cstr(download->url);
}

void app_image_download_cancel(app_image_download_t* download) {
    download->cancelled = true;
    if(download->request != NULL) {
        net_cancel(download->request);
    }
    if(download->job != NULL) {
        job_cancel(download->job);
    }
}

bool app_game_set_cover(app_t* app, game_t* game, const void* data, size_t size) {
    m_string_t cover;
    m_string_init(cover);
    const bool written = images_set_cover(app->images_dir, game->id, data, size, cover);
    if(m_string_empty_p(cover)) {
        images_covers_erase(app->images_covers, game->id);
    } else {
        images_covers_set_at(app->images_covers, game->id, cover);
    }
    app_images_cover_changed(app, game->id);
    m_string_clear(cover);
    return written;
}
