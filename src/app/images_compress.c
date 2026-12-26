#include "_app.h"

#include <SDL3/SDL_cpuinfo.h>
#include <SDL3/SDL_filesystem.h>

#include "images/decode.h"
#include "images/layout.h"

#define PFX "App"

// One cover at a time
struct app_compress_t {
    app_t* app;
    job_t* job;
    tex_compress_t format;
    game_id_t id;
    uint32_t version;
    plat_path_t* cover;
    plat_path_t* cache;
    // Set by the worker
    bool compressed;
    m_string_t error;
};

// Finds the covers without a cache in the format on a worker, so only those are queued and
// counted as left to compress
struct app_compress_scan_t {
    app_t* app;
    job_t* job;
    tex_compress_t format;
    plat_path_t* images_dir;
    images_covers_t covers;
    game_id_array_t missing;
};

static plat_path_t* app_compress_temp_path(plat_path_t* cache) {
    m_string_t path;
    m_string_init_printf(path, "%s" IMAGES_TEMP_SUFFIX, plat_path_cstr(cache));
    plat_path_t* temp = plat_path_init(m_string_get_cstr(path));
    m_string_clear(path);
    return temp;
}

// A cover that is already being compressed isn't queued again, unless it changed meanwhile
static bool app_compress_is_current(app_t* app, game_id_t id) {
    const app_compress_t* compress = app->images_compress;
    return compress != NULL && compress->id == id &&
           compress->version == app_game_cover_version(app, id);
}

static void app_compress_work(job_t* job, void* ctx) {
    app_compress_t* compress = ctx;
    if(job_is_cancelled(job) || plat_path_is_file(compress->cache)) return;
    const char* cover = plat_path_cstr(compress->cover);
    images_frames_t frames;
    const bool decoded = images_is_python_cache(cover) ?
                             images_decode_python_cache(
                                 cover,
                                 true,
                                 (images_gpu_formats_t){},
                                 NULL,
                                 &frames,
                                 compress->error) :
                             images_decode(cover, true, NULL, &frames, compress->error);
    if(!decoded) return;
    size_t size;
    void* data = images_compress(
        &frames,
        compress->format,
        (uint32_t)MAX(SDL_GetNumLogicalCPUCores(), 1),
        &size,
        compress->error);
    images_frames_free(&frames);
    if(data != NULL) {
        plat_path_t* temp = app_compress_temp_path(compress->cache);
        compress->compressed = plat_path_write_raw(temp, data, size);
        if(!compress->compressed) {
            m_string_printf(compress->error, "Can't write %s", plat_path_cstr(temp));
        }
        plat_path_free(temp);
        free(data);
    }
}

static void app_compress_free(app_compress_t* compress) {
    plat_path_free(compress->cover);
    plat_path_free(compress->cache);
    m_string_clear(compress->error);
    free(compress);
}

static void app_compress_done(void* ctx, bool cancelled) {
    app_compress_t* compress = ctx;
    app_t* app = compress->app;
    if(cancelled) {
        app_compress_free(compress);
        return;
    }
    app->images_compress = NULL;

    const app_compress_t* item = compress;
    plat_path_t* temp = app_compress_temp_path(item->cache);
    const bool current = app_game_cover_version(app, item->id) == item->version &&
                         app->settings->tex_compress == compress->format;
    if(compress->compressed && current) {
        const bool python_cache = images_is_python_cache(plat_path_cstr(item->cover));
        if(SDL_RenamePath(plat_path_cstr(temp), plat_path_cstr(item->cache))) {
            PLAT_LOG_D(PFX, "Compressed cover of game %d", item->id);
            if(python_cache) {
                // Python's caches are only the cover when they're all there is, so the new one
                // replaces them
                app_game_cover_keep_only(app, item->id, plat_path_name(item->cache));
            } else if(app->settings->tex_compress_replace) {
                app_game_cover_keep_only(app, item->id, plat_path_name(item->cache));
            }
            // Reloaded from the cache
            app_images_touch(app, item->id);
        } else {
            PLAT_LOG_W(PFX, "Can't move %s: %s", plat_path_cstr(temp), SDL_GetError());
        }
    } else if(compress->compressed) {
        // The cover or the format changed meanwhile
        SDL_RemovePath(plat_path_cstr(temp));
    } else if(!m_string_empty_p(compress->error) && current) {
        PLAT_LOG_W(PFX, "Cover of game %d: %s", item->id, m_string_get_cstr(compress->error));
        app_image_errors_set_at(app->images_compress_errors, item->id, compress->error);
    }
    plat_path_free(temp);
    app_compress_free(compress);
    app_images_compress_next(app);
}

void app_images_compress_next(app_t* app) {
    const tex_compress_t format = app->settings->tex_compress;
    if(app->images_compress != NULL || !app->images_loaded || format == TEX_COMPRESS_DISABLED) {
        return;
    }
    while(!game_id_array_empty_p(app->images_compress_queue)) {
        game_id_t id;
        game_id_array_pop_at(&id, app->images_compress_queue, 0);
        const m_string_t* name = images_covers_get(app->images_covers, id);
        // Nothing to compress from when compress replace left only a cache
        if(name == NULL || images_is_cache(m_string_get_cstr(*name)) ||
           app_image_errors_get(app->images_compress_errors, id) != NULL) {
            continue;
        }
        app_compress_t* compress = calloc(1, sizeof(app_compress_t));
        compress->app = app;
        compress->format = format;
        m_string_init(compress->error);
        compress->id = id;
        compress->version = app_game_cover_version(app, id);
        compress->cover = app_game_cover_path(app, id);
        compress->cache = app_game_cache_path(app, id, format);
        app->images_compress = compress;
        compress->job = jobs_submit(app->jobs, app_compress_work, app_compress_done, compress);
        return;
    }
}

static void app_compress_scan_work(job_t* job, void* ctx) {
    app_compress_scan_t* scan = ctx;
    for each(const images_covers_itref_t*, pair, images_covers_t, scan->covers) {
        if(job_is_cancelled(job)) return;
        if(images_is_cache(m_string_get_cstr(pair->value))) continue;
        char name[48];
        images_cache_name(pair->key, scan->format, name, sizeof(name));
        plat_path_t* cache = images_cover_dir(scan->images_dir, pair->key);
        plat_path_join(cache, name);
        if(!plat_path_is_file(cache)) {
            game_id_array_push_back(scan->missing, pair->key);
        }
        plat_path_free(cache);
    }
}

static void app_compress_scan_done(void* ctx, bool cancelled) {
    app_compress_scan_t* scan = ctx;
    app_t* app = scan->app;
    if(!cancelled && app->images_compress_scan == scan) {
        app->images_compress_scan = NULL;
        // After the ones queued meanwhile, which are being shown
        for each(game_id_t*, id, game_id_array_t, scan->missing) {
            bool queued = app_compress_is_current(app, *id);
            for each(game_id_t*, other, game_id_array_t, app->images_compress_queue) {
                queued = queued || *other == *id;
            }
            if(!queued) {
                game_id_array_push_back(app->images_compress_queue, *id);
            }
        }
        app_images_compress_next(app);
    }
    game_id_array_clear(scan->missing);
    images_covers_clear(scan->covers);
    plat_path_free(scan->images_dir);
    free(scan);
}

void app_images_compress_all(app_t* app) {
    game_id_array_reset(app->images_compress_queue);
    if(app->images_compress != NULL) {
        job_cancel(app->images_compress->job);
        app->images_compress = NULL;
    }
    if(app->images_compress_scan != NULL) {
        job_cancel(app->images_compress_scan->job);
        app->images_compress_scan = NULL;
    }
    app_image_errors_reset(app->images_compress_errors);
    if(app->settings->tex_compress == TEX_COMPRESS_DISABLED) return;
    app_compress_scan_t* scan = malloc(sizeof(app_compress_scan_t));
    scan->app = app;
    scan->format = app->settings->tex_compress;
    scan->images_dir = plat_path_dup(app->images_dir);
    images_covers_init_set(scan->covers, app->images_covers);
    game_id_array_init(scan->missing);
    app->images_compress_scan = scan;
    scan->job = jobs_submit(app->jobs, app_compress_scan_work, app_compress_scan_done, scan);
}

void app_images_compress_first(app_t* app, game_id_t id) {
    if(app->settings->tex_compress == TEX_COMPRESS_DISABLED || app_compress_is_current(app, id)) {
        return;
    }
    for(size_t i = 0; i < game_id_array_size(app->images_compress_queue); i++) {
        if(*game_id_array_get(app->images_compress_queue, i) == id) {
            game_id_array_erase(app->images_compress_queue, i);
            break;
        }
    }
    game_id_array_push_at(app->images_compress_queue, 0, id);
    app_images_compress_next(app);
}

size_t app_images_compressing(app_t* app) {
    return game_id_array_size(app->images_compress_queue) + (app->images_compress != NULL ? 1 : 0);
}

const char* app_game_cover_error(app_t* app, game_id_t id) {
    const m_string_t* error = app_image_errors_get(app->images_compress_errors, id);
    return error != NULL ? m_string_get_cstr(*error) : NULL;
}
