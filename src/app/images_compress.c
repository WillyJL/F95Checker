#include "_app.h"

#include <SDL3/SDL_cpuinfo.h>
#include <SDL3/SDL_filesystem.h>

#include "images/decode.h"
#include "images/format.h"
#include "images/layout.h"

#define PFX "App"

// One cover or preview at a time
struct app_compress_t {
    app_t* app;
    job_t* job;
    images_compress_settings_t settings;
    game_id_t id;
    uint32_t version;
    // Empty for the cover
    m_string_t preview;
    plat_path_t* source;
    // Set by the worker
    images_compress_kind_t kind;
    plat_path_t* target;
    plat_path_t* temp;
    bool compressed;
    m_string_t error;
    // For the debug log
    size_t frames;
    size_t size;
    plat_time_ms_t decode_ms;
    plat_time_ms_t encode_ms;
};

// Finds the covers and previews left to compress on a worker, so only those are queued and
// counted as left to compress
struct app_compress_scan_t {
    app_t* app;
    job_t* job;
    images_compress_settings_t settings;
    plat_path_t* images_dir;
    images_covers_t covers;
    game_id_array_t missing;
    images_preview_files_t previews;
};

images_compress_settings_t app_images_compress_settings(app_t* app) {
    return (images_compress_settings_t){
        .anim_covers = app->settings->anim_compress_covers,
        .anim_previews = app->settings->anim_compress_previews,
        .tex = app->settings->tex_compress,
        .tex_covers = app->settings->tex_compress_covers,
        .tex_previews = app->settings->tex_compress_previews,
    };
}

static bool app_compress_settings_equal(
    const images_compress_settings_t* a,
    const images_compress_settings_t* b) {
    return a->anim_covers == b->anim_covers && a->anim_previews == b->anim_previews &&
           a->tex == b->tex && a->tex_covers == b->tex_covers &&
           a->tex_previews == b->tex_previews;
}

// Nothing to ever compress with these settings
static bool app_compress_disabled(const images_compress_settings_t* settings) {
    return settings->anim_covers != ANIM_COMPRESS_AV1 &&
           settings->anim_previews != ANIM_COMPRESS_AV1 &&
           (settings->tex == TEX_COMPRESS_DISABLED ||
            (!settings->tex_covers && !settings->tex_previews &&
             settings->anim_covers != ANIM_COMPRESS_TEXTURE &&
             settings->anim_previews != ANIM_COMPRESS_TEXTURE));
}

// Only reading the start of AVIFs, GIFs are animations by name and other formats never are
static bool app_compress_is_animation(plat_path_t* path) {
    const char* name = plat_path_name(path);
    const size_t size = strlen(name);
    if(size > 4 && strcmp(name + size - 4, ".gif") == 0) return true;
    if(size > 5 && strcmp(name + size - 5, ".avif") == 0) {
        return images_file_is_animation(plat_path_cstr(path));
    }
    return false;
}

// What there's left to do for it, NONE if nothing or it's done
static images_compress_kind_t app_compress_needed(
    plat_path_t* source,
    bool preview,
    const images_compress_settings_t* settings,
    plat_path_t** target) {
    const char* name = plat_path_name(source);
    const images_compress_kind_t kind = images_compress_kind(
        name,
        app_compress_is_animation(source),
        preview,
        settings);
    if(kind == IMAGES_COMPRESS_NONE) return kind;
    m_string_t target_name;
    m_string_init(target_name);
    if(kind == IMAGES_COMPRESS_AV1) {
        images_av1_name(name, target_name);
    } else if(preview) {
        images_preview_cache_name(name, settings->tex, target_name);
    } else {
        char cache[48];
        game_id_t id = (game_id_t)strtol(name, NULL, 10);
        images_cache_name(id, settings->tex, cache, sizeof(cache));
        m_string_set_cstr(target_name, cache);
    }
    plat_path_t* path = plat_path_dup(source);
    plat_path_parent(path);
    plat_path_join(path, m_string_get_cstr(target_name));
    m_string_clear(target_name);
    // A texture cache is done once it's there, the AVIF replaces what it's made from
    if(kind == IMAGES_COMPRESS_TEXTURE && plat_path_is_file(path)) {
        plat_path_free(path);
        return IMAGES_COMPRESS_NONE;
    }
    if(target != NULL) {
        *target = path;
    } else {
        plat_path_free(path);
    }
    return kind;
}

// Next to the target, previews' not named like a preview, or scanning the game's previews while
// it's written would delete it
static plat_path_t* app_compress_temp_path(plat_path_t* target, bool preview) {
    m_string_t name;
    m_string_init_printf(
        name,
        "%s%s" IMAGES_TEMP_SUFFIX,
        preview ? "compress-" : "",
        plat_path_name(target));
    plat_path_t* temp = plat_path_dup(target);
    plat_path_parent(temp);
    plat_path_join(temp, m_string_get_cstr(name));
    m_string_clear(name);
    return temp;
}

// A cover that is already being compressed isn't queued again, unless it changed meanwhile
static bool app_compress_is_current(app_t* app, game_id_t id) {
    const app_compress_t* compress = app->images_compress;
    return compress != NULL && m_string_empty_p(compress->preview) && compress->id == id &&
           compress->version == app_game_cover_version(app, id);
}

static bool app_compress_is_current_preview(app_t* app, game_id_t id, const char* file) {
    const app_compress_t* compress = app->images_compress;
    return compress != NULL && compress->id == id &&
           m_string_equal_cstr_p(compress->preview, file);
}

static void app_compress_work(job_t* job, void* ctx) {
    app_compress_t* compress = ctx;
    if(job_is_cancelled(job)) return;
    const bool preview = !m_string_empty_p(compress->preview);
    compress->kind = app_compress_needed(
        compress->source,
        preview,
        &compress->settings,
        &compress->target);
    if(compress->kind == IMAGES_COMPRESS_NONE) return;
    const char* source = plat_path_cstr(compress->source);
    const plat_time_ms_t start = plat_time_get_mono_ms();
    images_frames_t frames;
    const bool decoded = images_is_python_cache(source) ?
                             images_decode_python_cache(
                                 source,
                                 true,
                                 (images_gpu_formats_t){},
                                 NULL,
                                 &frames,
                                 compress->error) :
                             images_decode(source, true, NULL, &frames, compress->error);
    if(!decoded) return;
    const plat_time_ms_t decoded_at = plat_time_get_mono_ms();
    compress->decode_ms = decoded_at - start;
    compress->frames = frames.count;
    const uint32_t threads = (uint32_t)MAX(SDL_GetNumLogicalCPUCores(), 1);
    size_t size;
    void* data = compress->kind == IMAGES_COMPRESS_AV1 ?
                     images_compress_av1(&frames, threads, &size, compress->error) :
                     images_compress(
                         &frames,
                         compress->settings.tex,
                         threads,
                         &size,
                         compress->error);
    images_frames_free(&frames);
    compress->encode_ms = plat_time_get_mono_ms() - decoded_at;
    if(data != NULL) {
        compress->size = size;
        compress->temp = app_compress_temp_path(compress->target, preview);
        compress->compressed = plat_path_write_raw(compress->temp, data, size);
        if(!compress->compressed) {
            m_string_printf(compress->error, "Can't write %s", plat_path_cstr(compress->temp));
        }
        free(data);
    }
}

static void app_compress_free(app_compress_t* compress) {
    plat_path_free(compress->source);
    if(compress->target != NULL) {
        plat_path_free(compress->target);
    }
    if(compress->temp != NULL) {
        plat_path_free(compress->temp);
    }
    m_string_clear(compress->preview);
    m_string_clear(compress->error);
    free(compress);
}

static void app_compress_cover_done(app_t* app, const app_compress_t* compress) {
    const game_id_t id = compress->id;
    const char* name = plat_path_name(compress->target);
    PLAT_LOG_D(
        PFX,
        "Compressed cover of game %d to %s: %zu frames, decoded in %" PRId64
        " ms, encoded in %" PRId64 " ms, %zu KiB",
        id,
        name,
        compress->frames,
        (int64_t)compress->decode_ms,
        (int64_t)compress->encode_ms,
        compress->size / 1024);
    if(compress->kind == IMAGES_COMPRESS_AV1) {
        // Replaces the original and its caches, then gets a cache itself if it's still
        app_game_cover_keep_only(app, id, name);
        if(app->settings->tex_compress != TEX_COMPRESS_DISABLED &&
           app->settings->tex_compress_covers) {
            game_id_array_push_at(app->images_compress_queue, 0, id);
        }
    } else if(images_is_python_cache(plat_path_name(compress->source))) {
        // Python's caches are only the cover when they're all there is, so the new one replaces
        // them
        app_game_cover_keep_only(app, id, name);
    } else if(app->settings->tex_compress_replace) {
        app_game_cover_keep_only(app, id, name);
    }
    // Reloaded from the new file
    app_images_touch(app, id);
}

// At the front
static void app_compress_queue_preview(
    images_preview_files_ptr queue,
    game_id_t id,
    const char* file) {
    images_preview_file_t next;
    images_preview_file_init(next);
    next->id = id;
    m_string_set_cstr(next->file, file);
    images_preview_files_push_at(queue, 0, next);
    images_preview_file_clear(next);
}

static void app_compress_preview_done(app_t* app, const app_compress_t* compress) {
    const game_id_t id = compress->id;
    const char* file = m_string_get_cstr(compress->preview);
    const char* name = plat_path_name(compress->target);
    PLAT_LOG_D(
        PFX,
        "Compressed preview %s of game %d to %s: %zu frames, decoded in %" PRId64
        " ms, encoded in %" PRId64 " ms, %zu KiB",
        file,
        id,
        name,
        compress->frames,
        (int64_t)compress->decode_ms,
        (int64_t)compress->encode_ms,
        compress->size / 1024);
    if(compress->kind == IMAGES_COMPRESS_AV1) {
        app_game_preview_keep_only(app, id, file, name);
        if(app->settings->tex_compress != TEX_COMPRESS_DISABLED &&
           app->settings->tex_compress_previews) {
            app_compress_queue_preview(app->images_compress_previews, id, name);
        }
    } else if(app->settings->tex_compress_replace) {
        app_game_preview_keep_only(app, id, file, name);
    }
}

static void app_compress_done(void* ctx, bool cancelled) {
    app_compress_t* compress = ctx;
    app_t* app = compress->app;
    if(cancelled) {
        app_compress_free(compress);
        return;
    }
    app->images_compress = NULL;

    const bool preview = !m_string_empty_p(compress->preview);
    const images_compress_settings_t settings = app_images_compress_settings(app);
    // Previews don't change while compressed, their files are named after their url, but can be
    // deleted when no longer wanted
    const bool current = app_compress_settings_equal(&compress->settings, &settings) &&
                         (preview ?
                              plat_path_is_file(compress->source) :
                              app_game_cover_version(app, compress->id) == compress->version);
    if(compress->compressed && current) {
        if(SDL_RenamePath(plat_path_cstr(compress->temp), plat_path_cstr(compress->target))) {
            if(preview) {
                app_compress_preview_done(app, compress);
            } else {
                app_compress_cover_done(app, compress);
            }
        } else {
            PLAT_LOG_W(PFX, "Can't move %s: %s", plat_path_cstr(compress->temp), SDL_GetError());
            SDL_RemovePath(plat_path_cstr(compress->temp));
        }
    } else if(compress->compressed) {
        // The cover or the settings changed meanwhile
        SDL_RemovePath(plat_path_cstr(compress->temp));
    } else if(!m_string_empty_p(compress->error) && current) {
        if(preview) {
            PLAT_LOG_W(
                PFX,
                "Preview %s of game %d: %s",
                m_string_get_cstr(compress->preview),
                compress->id,
                m_string_get_cstr(compress->error));
        } else {
            PLAT_LOG_W(
                PFX,
                "Cover of game %d: %s",
                compress->id,
                m_string_get_cstr(compress->error));
            app_image_errors_set_at(app->images_compress_errors, compress->id, compress->error);
        }
    }
    app_compress_free(compress);
    app_images_compress_next(app);
}

static void app_compress_start(app_t* app, game_id_t id, const char* preview, plat_path_t* source) {
    app_compress_t* compress = calloc(1, sizeof(app_compress_t));
    compress->app = app;
    compress->settings = app_images_compress_settings(app);
    compress->id = id;
    compress->version = app_game_cover_version(app, id);
    m_string_init_set_cstr(compress->preview, preview);
    compress->source = source;
    m_string_init(compress->error);
    app->images_compress = compress;
    compress->job = jobs_submit(app->jobs, app_compress_work, app_compress_done, compress);
}

void app_images_compress_next(app_t* app) {
    const images_compress_settings_t settings = app_images_compress_settings(app);
    if(app->images_compress != NULL || !app->images_loaded || app_compress_disabled(&settings)) {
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
        app_compress_start(app, id, "", app_game_cover_path(app, id));
        return;
    }
    while(!images_preview_files_empty_p(app->images_compress_previews)) {
        images_preview_file_t next;
        images_preview_file_init(next);
        images_preview_files_pop_at(&next, app->images_compress_previews, 0);
        plat_path_t* source = images_previews_dir(app->images_dir, next->id);
        plat_path_join(source, m_string_get_cstr(next->file));
        app_compress_start(app, next->id, m_string_get_cstr(next->file), source);
        images_preview_file_clear(next);
        return;
    }
}

static void app_compress_scan_work(job_t* job, void* ctx) {
    app_compress_scan_t* scan = ctx;
    for each(const images_covers_itref_t*, pair, images_covers_t, scan->covers) {
        if(job_is_cancelled(job)) return;
        plat_path_t* cover = images_cover_dir(scan->images_dir, pair->key);
        plat_path_join(cover, m_string_get_cstr(pair->value));
        if(app_compress_needed(cover, false, &scan->settings, NULL) != IMAGES_COMPRESS_NONE) {
            game_id_array_push_back(scan->missing, pair->key);
        }
        plat_path_free(cover);
    }
    images_preview_files_t previews;
    images_preview_files_init(previews);
    images_previews_list(scan->images_dir, previews);
    for each(images_preview_file_t*, file, images_preview_files_t, previews) {
        if(job_is_cancelled(job)) break;
        plat_path_t* path = images_previews_dir(scan->images_dir, (*file)->id);
        plat_path_join(path, m_string_get_cstr((*file)->file));
        if(app_compress_needed(path, true, &scan->settings, NULL) != IMAGES_COMPRESS_NONE) {
            images_preview_files_push_back(scan->previews, *file);
        }
        plat_path_free(path);
    }
    images_preview_files_clear(previews);
}

static bool app_compress_preview_queued(app_t* app, game_id_t id, const char* file) {
    for each(images_preview_file_t*, other, images_preview_files_t, app->images_compress_previews) {
        if((*other)->id == id && m_string_equal_cstr_p((*other)->file, file)) return true;
    }
    return false;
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
        for each(images_preview_file_t*, file, images_preview_files_t, scan->previews) {
            const char* name = m_string_get_cstr((*file)->file);
            if(!app_compress_is_current_preview(app, (*file)->id, name) &&
               !app_compress_preview_queued(app, (*file)->id, name)) {
                images_preview_files_push_back(app->images_compress_previews, *file);
            }
        }
        app_images_compress_next(app);
    }
    images_preview_files_clear(scan->previews);
    game_id_array_clear(scan->missing);
    images_covers_clear(scan->covers);
    plat_path_free(scan->images_dir);
    free(scan);
}

void app_images_compress_all(app_t* app) {
    game_id_array_reset(app->images_compress_queue);
    images_preview_files_reset(app->images_compress_previews);
    if(app->images_compress != NULL) {
        job_cancel(app->images_compress->job);
        app->images_compress = NULL;
    }
    if(app->images_compress_scan != NULL) {
        job_cancel(app->images_compress_scan->job);
        app->images_compress_scan = NULL;
    }
    app_image_errors_reset(app->images_compress_errors);
    const images_compress_settings_t settings = app_images_compress_settings(app);
    if(app_compress_disabled(&settings)) return;
    app_compress_scan_t* scan = malloc(sizeof(app_compress_scan_t));
    scan->app = app;
    scan->settings = settings;
    scan->images_dir = plat_path_dup(app->images_dir);
    images_covers_init_set(scan->covers, app->images_covers);
    game_id_array_init(scan->missing);
    images_preview_files_init(scan->previews);
    app->images_compress_scan = scan;
    scan->job = jobs_submit(app->jobs, app_compress_scan_work, app_compress_scan_done, scan);
}

void app_images_compress_first(app_t* app, game_id_t id) {
    const images_compress_settings_t settings = app_images_compress_settings(app);
    if(app_compress_disabled(&settings) || app_compress_is_current(app, id)) return;
    for(size_t i = 0; i < game_id_array_size(app->images_compress_queue); i++) {
        if(*game_id_array_get(app->images_compress_queue, i) == id) {
            game_id_array_erase(app->images_compress_queue, i);
            break;
        }
    }
    game_id_array_push_at(app->images_compress_queue, 0, id);
    app_images_compress_next(app);
}

void app_images_compress_preview_first(app_t* app, game_id_t id, const char* file) {
    const images_compress_settings_t settings = app_images_compress_settings(app);
    if(app_compress_disabled(&settings) || app_compress_is_current_preview(app, id, file)) return;
    images_preview_files_ptr queue = app->images_compress_previews;
    for(size_t i = 0; i < images_preview_files_size(queue); i++) {
        const images_preview_file_t* other = images_preview_files_cget(queue, i);
        if((*other)->id == id && m_string_equal_cstr_p((*other)->file, file)) {
            images_preview_files_erase(queue, i);
            break;
        }
    }
    app_compress_queue_preview(queue, id, file);
    app_images_compress_next(app);
}

size_t app_images_compressing(app_t* app) {
    return game_id_array_size(app->images_compress_queue) +
           images_preview_files_size(app->images_compress_previews) +
           (app->images_compress != NULL ? 1 : 0);
}

const char* app_game_cover_error(app_t* app, game_id_t id) {
    const m_string_t* error = app_image_errors_get(app->images_compress_errors, id);
    return error != NULL ? m_string_get_cstr(*error) : NULL;
}
