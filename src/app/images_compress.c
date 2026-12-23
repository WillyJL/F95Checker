#include "_app.h"

#include <SDL3/SDL_cpuinfo.h>
#include <SDL3/SDL_filesystem.h>
#include <stdatomic.h>

#include "images/decode.h"
#include "images/layout.h"

#define PFX "App"

// Checked per job, so covers that are already compressed don't each take a round trip
#define APP_COMPRESS_BATCH 64

typedef struct {
    game_id_t id;
    uint32_t version;
    plat_path_t* cover;
    plat_path_t* cache;
} app_compress_item_t;

struct app_compress_t {
    app_t* app;
    job_t* job;
    tex_compress_t format;
    app_compress_item_t items[APP_COMPRESS_BATCH];
    size_t count;
    // Set by the worker
    size_t checked;
    bool compressed;
    m_string_t error;
    atomic_size_t frames;
};

static plat_path_t* app_compress_temp_path(plat_path_t* cache) {
    m_string_t path;
    m_string_init_printf(path, "%s" IMAGES_TEMP_SUFFIX, plat_path_cstr(cache));
    plat_path_t* temp = plat_path_init(m_string_get_cstr(path));
    m_string_clear(path);
    return temp;
}

static void app_compress_work(job_t* job, void* ctx) {
    app_compress_t* compress = ctx;
    for(; compress->checked < compress->count; compress->checked++) {
        if(job_is_cancelled(job)) return;
        const app_compress_item_t* item = &compress->items[compress->checked];
        const char* cover = plat_path_cstr(item->cover);
        if(plat_path_is_file(item->cache)) continue;

        images_frames_t frames;
        const bool decoded = images_is_python_cache(cover) ?
                                 images_decode_python_cache(
                                     cover,
                                     true,
                                     (images_gpu_formats_t){},
                                     &frames,
                                     compress->error) :
                                 images_decode(cover, true, &frames, compress->error);
        if(!decoded) {
            compress->checked++;
            return;
        }
        atomic_store(&compress->frames, frames.count);
        size_t size;
        void* data = images_compress(
            &frames,
            compress->format,
            (uint32_t)MAX(SDL_GetNumLogicalCPUCores(), 1),
            &size,
            compress->error);
        images_frames_free(&frames);
        if(data != NULL) {
            plat_path_t* temp = app_compress_temp_path(item->cache);
            compress->compressed = plat_path_write_raw(temp, data, size);
            if(!compress->compressed) {
                m_string_printf(compress->error, "Can't write %s", plat_path_cstr(temp));
            }
            plat_path_free(temp);
            free(data);
        }
        compress->checked++;
        return;
    }
}

static void app_compress_free(app_compress_t* compress) {
    for(size_t i = 0; i < compress->count; i++) {
        plat_path_free(compress->items[i].cover);
        plat_path_free(compress->items[i].cache);
    }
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

    // The last one checked is the one compressed or failed
    const app_compress_item_t* item = compress->checked > 0 ?
                                          &compress->items[compress->checked - 1] :
                                          NULL;
    plat_path_t* temp = NULL;
    if(item != NULL) {
        temp = app_compress_temp_path(item->cache);
    }
    const bool current = item != NULL && app_game_cover_version(app, item->id) == item->version &&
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
    if(temp != NULL) {
        plat_path_free(temp);
    }

    // Back in line, unless the format changed meanwhile and it was all cleared
    if(app->settings->tex_compress == compress->format) {
        for(size_t i = compress->count; i > compress->checked; i--) {
            game_id_array_push_at(app->images_compress_queue, 0, compress->items[i - 1].id);
        }
    }
    app_compress_free(compress);
    app_images_compress_next(app);
}

void app_images_compress_next(app_t* app) {
    const tex_compress_t format = app->settings->tex_compress;
    if(app->images_compress != NULL || !app->images_loaded || format == TEX_COMPRESS_DISABLED) {
        return;
    }
    app_compress_t* compress = NULL;
    while(
        !game_id_array_empty_p(app->images_compress_queue) &&
        (compress == NULL || compress->count < APP_COMPRESS_BATCH)) {
        game_id_t id;
        game_id_array_pop_at(&id, app->images_compress_queue, 0);
        const m_string_t* name = images_covers_get(app->images_covers, id);
        // Nothing to compress from when compress replace left only a cache
        if(name == NULL || images_is_cache(m_string_get_cstr(*name)) ||
           app_image_errors_get(app->images_compress_errors, id) != NULL) {
            continue;
        }
        if(compress == NULL) {
            compress = calloc(1, sizeof(app_compress_t));
            compress->app = app;
            compress->format = format;
            m_string_init(compress->error);
        }
        app_compress_item_t* item = &compress->items[compress->count++];
        item->id = id;
        item->version = app_game_cover_version(app, id);
        item->cover = app_game_cover_path(app, id);
        item->cache = app_game_cache_path(app, id, format);
    }
    if(compress == NULL) return;
    app->images_compress = compress;
    compress->job = jobs_submit(app->jobs, app_compress_work, app_compress_done, compress);
}

void app_images_compress_all(app_t* app) {
    game_id_array_reset(app->images_compress_queue);
    if(app->images_compress != NULL) {
        job_cancel(app->images_compress->job);
        app->images_compress = NULL;
    }
    app_image_errors_reset(app->images_compress_errors);
    if(app->settings->tex_compress == TEX_COMPRESS_DISABLED) return;
    for each(const images_covers_itref_t*, pair, images_covers_t, app->images_covers) {
        game_id_array_push_back(app->images_compress_queue, pair->key);
    }
    app_images_compress_next(app);
}

void app_images_compress_first(app_t* app, game_id_t id) {
    if(app->settings->tex_compress == TEX_COMPRESS_DISABLED) return;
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
    if(app->images_compress == NULL) return 0;
    return MAX(atomic_load(&app->images_compress->frames), 1);
}

const char* app_game_cover_error(app_t* app, game_id_t id) {
    const m_string_t* error = app_image_errors_get(app->images_compress_errors, id);
    return error != NULL ? m_string_get_cstr(*error) : NULL;
}
