#include "_app.h"

#include "images/layout.h"

#define PFX "App"

typedef struct {
    app_t* app;
    app_previews_t* previews;
    plat_path_t* images_dir;
    m_string_list_t urls;
    images_previews_t found;
} app_previews_scan_t;

void app_previews_init(app_t* app) {
    app_previews_dict_init(app->images_previews);
    app->images_previews_downloads = 0;
}

static void app_previews_free_one(app_previews_t* previews) {
    plat_assert(previews->pending == 0);
    for each(app_preview_t**, item, app_preview_ptr_array_t, previews->items) {
        m_string_clear((*item)->url);
        m_string_clear((*item)->file);
        m_string_clear((*item)->error);
        free(*item);
    }
    app_preview_ptr_array_clear(previews->items);
    m_string_list_clear(previews->urls);
    free(previews);
}

void app_previews_free(app_t* app) {
    for each(const app_previews_dict_itref_t*, pair, app_previews_dict_t, app->images_previews) {
        app_previews_free_one(pair->value);
    }
    app_previews_dict_clear(app->images_previews);
}

// Once nothing is pending
static void app_previews_settle(app_previews_t* previews) {
    if(previews->pending > 0) return;
    previews->loading = false;
    if(previews->unloaded) {
        app_previews_free_one(previews);
    }
}

static void app_previews_download_done(
    app_t* app,
    app_image_download_t* download,
    void* ctx,
    msgbox_t* error,
    bool cancelled) {
    app_preview_t* item = ctx;
    app_previews_t* previews = item->previews;
    item->download = NULL;
    previews->pending--;
    app->images_previews_downloads--;
    if(!cancelled && !previews->unloaded) {
        if(error != NULL) {
            PLAT_LOG_W(
                PFX,
                "Preview of game %d: %s",
                previews->id,
                m_string_get_cstr(error->message));
            m_string_set(item->error, error->message);
        } else if(app_image_download_file(download)[0] != '\0') {
            m_string_set_cstr(item->file, app_image_download_file(download));
            app_images_compress_preview_first(app, previews->id, m_string_get_cstr(item->file));
        } else if(strcmp(app_image_download_url(download), "blocked") == 0) {
            m_string_set_cstr(item->error, "This image link blocks us! You can blame Imgur.");
        } else {
            m_string_set_cstr(item->error, "This image link cannot be reached anymore!");
        }
    }
    if(error != NULL) {
        msgbox_free(error);
    }
    app_previews_settle(previews);
}

static void app_previews_scan_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_previews_scan_t* scan = ctx;
    images_previews_scan(scan->images_dir, scan->previews->id, scan->urls, scan->found);
}

static void app_previews_scan_done(void* ctx, bool cancelled) {
    app_previews_scan_t* scan = ctx;
    app_t* app = scan->app;
    app_previews_t* previews = scan->previews;
    previews->scan = NULL;
    previews->pending--;
    if(!cancelled && !previews->unloaded) {
        for each(images_preview_t*, found, images_previews_t, scan->found) {
            app_preview_t* item = malloc(sizeof(app_preview_t));
            m_string_init_set((*item).url, (*found)->url);
            m_string_init_set((*item).file, (*found)->file);
            m_string_init(item->error);
            item->download = NULL;
            item->previews = previews;
            app_preview_ptr_array_push_back(previews->items, item);
        }
        for each(app_preview_t**, item, app_preview_ptr_array_t, previews->items) {
            if(!m_string_empty_p((*item)->file)) continue;
            previews->pending++;
            app->images_previews_downloads++;
            (*item)->download = app_image_download_preview(
                app,
                previews->id,
                m_string_get_cstr((*item)->url),
                app_previews_download_done,
                *item);
        }
    }
    images_previews_clear(scan->found);
    m_string_list_clear(scan->urls);
    plat_path_free(scan->images_dir);
    free(scan);
    app_previews_settle(previews);
}

void app_previews_load(app_t* app, game_t* game) {
    app_previews_t** found = app_previews_dict_get(app->images_previews, game->id);
    if(found != NULL && m_string_list_equal_p((*found)->urls, game->previews_urls)) return;
    app_previews_unload(app, game->id);
    if(m_string_list_empty_p(game->previews_urls)) return;
    app_previews_t* previews = malloc(sizeof(app_previews_t));
    previews->id = game->id;
    app_preview_ptr_array_init(previews->items);
    m_string_list_init_set(previews->urls, game->previews_urls);
    previews->loading = true;
    previews->pending = 1;
    previews->unloaded = false;
    app_previews_dict_set_at(app->images_previews, game->id, previews);

    app_previews_scan_t* scan = malloc(sizeof(app_previews_scan_t));
    scan->app = app;
    scan->previews = previews;
    scan->images_dir = plat_path_dup(app->images_dir);
    m_string_list_init_set(scan->urls, game->previews_urls);
    images_previews_init(scan->found);
    previews->scan = jobs_submit(app->jobs, app_previews_scan_work, app_previews_scan_done, scan);
}

void app_previews_unload(app_t* app, game_id_t id) {
    app_previews_t** found = app_previews_dict_get(app->images_previews, id);
    if(found == NULL) return;
    app_previews_t* previews = *found;
    app_previews_dict_erase(app->images_previews, id);
    previews->unloaded = true;
    if(previews->scan != NULL) {
        job_cancel(previews->scan);
    }
    for each(app_preview_t**, item, app_preview_ptr_array_t, previews->items) {
        if((*item)->download != NULL) {
            app_image_download_cancel((*item)->download);
        }
    }
    app_previews_settle(previews);
}

const app_previews_t* app_game_previews(app_t* app, game_id_t id) {
    app_previews_t** found = app_previews_dict_get(app->images_previews, id);
    return found != NULL ? *found : NULL;
}

plat_path_t* app_game_preview_path(app_t* app, game_id_t id, size_t index) {
    const app_previews_t* previews = app_game_previews(app, id);
    if(previews == NULL || index >= app_preview_ptr_array_size(previews->items)) return NULL;
    const app_preview_t* item = *app_preview_ptr_array_cget(previews->items, index);
    if(m_string_empty_p(item->file)) return NULL;
    plat_path_t* path = images_previews_dir(app->images_dir, id);
    plat_path_join(path, m_string_get_cstr(item->file));
    return path;
}

plat_path_t* app_game_preview_cache_path(
    app_t* app,
    game_id_t id,
    size_t index,
    tex_compress_t format) {
    plat_path_t* path = app_game_preview_path(app, id, index);
    if(path == NULL) return NULL;
    m_string_t name;
    m_string_init(name);
    images_preview_cache_name(plat_path_name(path), format, name);
    plat_path_parent(path);
    plat_path_join(path, m_string_get_cstr(name));
    m_string_clear(name);
    return path;
}

void app_game_preview_keep_only(app_t* app, game_id_t id, const char* file, const char* keep) {
    images_preview_keep_only(app->images_dir, id, keep);
    app_previews_t** previews = app_previews_dict_get(app->images_previews, id);
    if(previews == NULL) return;
    for each(app_preview_t**, item, app_preview_ptr_array_t, (*previews)->items) {
        if(m_string_equal_cstr_p((*item)->file, file)) {
            m_string_set_cstr((*item)->file, keep);
        }
    }
}
