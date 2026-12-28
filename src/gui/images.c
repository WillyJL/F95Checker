#include "_images.h"

#include "images/decode.h"
#include "images/format.h"
#include "images/layout.h"

#define PFX "Gui"

// Spent uploading textures each frame, at least one is uploaded
#define GUI_IMAGES_UPLOAD_BUDGET_MS 4
// Shared by the textures uploaded in a frame, grown for a bigger one
#define GUI_IMAGES_STAGING_SIZE     (16 * 1024 * 1024)
// D3D12 copies from unaligned offsets through a temporary buffer
#define GUI_IMAGES_STAGING_ALIGN    512

typedef struct gui_image_load_t gui_image_load_t;

// Covers are 0, previews their index + 1
typedef uint64_t gui_image_key_t;

static gui_image_key_t gui_image_key(game_id_t id, size_t preview) {
    return (uint64_t)(uint32_t)id | (uint64_t)preview << 32;
}

// Times of a load for the debug log, 0 until reached
typedef struct {
    plat_time_ms_t queued;
    plat_time_ms_t started;
    plat_time_ms_t first_frame;
    plat_time_ms_t shown;
    plat_time_ms_t decoded;
    plat_time_ms_t gif_wait;
    // When it last started waiting for a GIF slot
    plat_time_ms_t deferred;
    const char* source;
    bool animation;
} gui_image_profile_t;

typedef struct {
    game_id_t id;
    size_t preview;
    uint32_t version;
    gui_image_status_t status;
    m_string_t error;
    // Decoded, waiting for upload. Only the durations are kept after.
    images_frames_t frames;
    bool decoded;
    SDL_GPUTexture** textures;
    size_t uploaded;
    // Shown while reloading, so it doesn't flicker
    SDL_GPUTexture** previous;
    size_t previous_count;
    ImVec2 previous_size;
    size_t frame;
    float32_t elapsed;
    int32_t animated_frame_count;
    bool used;
    gui_image_load_t* load;
    gui_image_profile_t profile;
} gui_image_t;

M_DICT_DEF2(gui_image_dict, gui_image_key_t, M_BASIC_OPLIST, gui_image_t*, M_PTR_OPLIST)
#define M_OPL_gui_image_dict_t() M_DICT_OPLIST(gui_image_dict, M_BASIC_OPLIST, M_PTR_OPLIST)

M_ARRAY_DEF(gui_image_ptr_array, gui_image_t*, M_PTR_OPLIST)
#define M_OPL_gui_image_ptr_array_t() M_ARRAY_OPLIST(gui_image_ptr_array, M_PTR_OPLIST)

typedef struct {
    SDL_GPUTexture* texture;
    uint32_t offset;
    uint32_t width;
    uint32_t height;
} gui_images_staged_t;

M_ARRAY_DEF(gui_images_staged_array, gui_images_staged_t, M_POD_OPLIST)
#define M_OPL_gui_images_staged_array_t() M_ARRAY_OPLIST(gui_images_staged_array, M_POD_OPLIST)

struct gui_images_t {
    gui_image_dict_t images;
    // Waiting for a free decode slot, in order of use
    gui_image_ptr_array_t queued;
    size_t decoding;
    // Animated images found while loading their first frame, waiting for a GIF slot to decode the
    // rest without taking a decode slot meanwhile. Python knew before decoding.
    gui_image_ptr_array_t gifs_queued;
    // Of the decoding ones, limited by image_decode_gif_max like Python
    size_t gifs_decoding;
    // Counted as decoding, for tests
    size_t gifs_held;
    images_gpu_formats_t gpu;
    // Kept between frames while loading, released once nothing is left to upload
    SDL_GPUTransferBuffer* staging;
    uint32_t staging_size;
    // Copied into the staging buffer this frame, uploaded once it's unmapped
    gui_images_staged_array_t staged;
    // Uploaded when first shown, only tried once
    SDL_GPUTexture* logo;
    bool logo_tried;
    // From the first load to when nothing is left to load or upload, for the debug log
    struct {
        plat_time_ms_t start;
        size_t loaded;
        size_t animations;
        size_t max_queued;
        size_t frames;
        bool compressing;
    } burst;
};

// Outlives the image if it's unloaded meanwhile
struct gui_image_load_t {
    gui_t* gui;
    gui_image_t* image;
    job_t* job;
    plat_path_t* path;
    // NULL without texture compression
    plat_path_t* cache;
    images_gpu_formats_t gpu;
    bool animated;
    bool preview;
    images_compress_settings_t compress;
    bool from_cache;
    // What's left to compress, found by the worker
    images_compress_kind_t compress_kind;
    // Granted to decode all frames of an animated image, else only its first one is
    bool gif_slot;
    // Frames the image already has from waiting for a GIF slot, skipped when decoding the rest
    size_t skip;
    // Animated and only decoded its first frame, waiting for a GIF slot
    bool deferred;
    // Set by the worker
    plat_time_ms_t first_frame;
    bool animation;
    plat_mutex_t* mutex;
    // Decoded and not handed to the image yet, guarded by the mutex
    images_frames_t pending;
    bool posted;
    m_string_t error;
    bool ok;
};

void gui_images_init(gui_t* gui) {
    gui->images = malloc(sizeof(struct gui_images_t));
    gui_image_dict_init(gui->images->images);
    gui_image_ptr_array_init(gui->images->queued);
    gui->images->decoding = 0;
    gui->images->gpu = (images_gpu_formats_t){};
    gui->images->logo = NULL;
    gui->images->logo_tried = false;
    gui->images->staging = NULL;
    gui->images->staging_size = 0;
    gui->images->burst = (typeof(gui->images->burst)){};
    gui_image_ptr_array_init(gui->images->gifs_queued);
    gui_images_staged_array_init(gui->images->staged);
    gui->images->gifs_decoding = 0;
    gui->images->gifs_held = 0;
    if(gui->window_gpu != NULL) {
        gui->images->gpu.bc7 = SDL_GPUTextureSupportsFormat(
            gui->window_gpu,
            SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM,
            SDL_GPU_TEXTURETYPE_2D,
            SDL_GPU_TEXTUREUSAGE_SAMPLER);
        gui->images->gpu.astc_6x6 = SDL_GPUTextureSupportsFormat(
            gui->window_gpu,
            SDL_GPU_TEXTUREFORMAT_ASTC_6x6_UNORM,
            SDL_GPU_TEXTURETYPE_2D,
            SDL_GPU_TEXTUREUSAGE_SAMPLER);
    }
    PLAT_LOG_D(
        PFX,
        "GPU texture formats: BC7 %s, ASTC 6x6 %s",
        gui->images->gpu.bc7 ? "yes" : "no",
        gui->images->gpu.astc_6x6 ? "yes" : "no");
}

// Headless in tests, where any non NULL texture will do
static void gui_images_release(gui_t* gui, SDL_GPUTexture** textures, size_t count) {
    for(size_t i = 0; i < count; i++) {
        if(gui->window_gpu != NULL) {
            SDL_ReleaseGPUTexture(gui->window_gpu, textures[i]);
        }
    }
    free(textures);
}

static void gui_images_release_textures(gui_t* gui, gui_image_t* image) {
    gui_images_release(gui, image->textures, image->uploaded);
    image->textures = NULL;
    image->uploaded = 0;
}

static void gui_images_release_previous(gui_t* gui, gui_image_t* image) {
    gui_images_release(gui, image->previous, image->previous_count);
    image->previous = NULL;
    image->previous_count = 0;
}

static void gui_images_dequeue_from(gui_image_ptr_array_ptr queued, gui_image_t* image) {
    for(size_t i = 0; i < gui_image_ptr_array_size(queued); i++) {
        if(*gui_image_ptr_array_get(queued, i) == image) {
            gui_image_ptr_array_erase(queued, i);
            return;
        }
    }
}

static void gui_images_dequeue(gui_t* gui, gui_image_t* image) {
    gui_images_dequeue_from(gui->images->queued, image);
    gui_images_dequeue_from(gui->images->gifs_queued, image);
}

// Back to not loaded, keeping the status so a missing or broken image isn't retried every frame
static void gui_images_unload(gui_t* gui, gui_image_t* image) {
    if(image->load != NULL) {
        image->load->image = NULL;
        job_cancel(image->load->job);
        image->load = NULL;
    }
    gui_images_dequeue(gui, image);
    gui_images_release_textures(gui, image);
    gui_images_release_previous(gui, image);
    if(image->decoded) {
        images_frames_free(&image->frames);
        image->decoded = false;
    }
    image->frame = 0;
    image->elapsed = 0.0f;
    image->profile = (gui_image_profile_t){};
}

static void gui_images_staging_release(gui_t* gui) {
    if(gui->images->staging == NULL) return;
    SDL_ReleaseGPUTransferBuffer(gui->window_gpu, gui->images->staging);
    gui->images->staging = NULL;
    gui->images->staging_size = 0;
}

static void gui_image_free(gui_t* gui, gui_image_t* image) {
    gui_images_unload(gui, image);
    m_string_clear(image->error);
    free(image);
}

void gui_images_free(gui_t* gui) {
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        if(pair->value->load != NULL) {
            pair->value->load->gui = NULL;
        }
        gui_image_free(gui, pair->value);
    }
    gui_image_dict_clear(gui->images->images);
    gui_image_ptr_array_clear(gui->images->queued);
    gui_image_ptr_array_clear(gui->images->gifs_queued);
    if(gui->images->logo != NULL && gui->window_gpu != NULL) {
        SDL_ReleaseGPUTexture(gui->window_gpu, gui->images->logo);
    }
    gui_images_staging_release(gui);
    gui_images_staged_array_clear(gui->images->staged);
    free(gui->images);
}

// Moves the frames decoded so far to the image, which uploads them from the next frame on
static void gui_images_take_frames(gui_image_load_t* load) {
    plat_mutex_acquire(load->mutex, PLAT_TIMEOUT_FOREVER);
    images_frames_t pending = load->pending;
    load->pending = (images_frames_t){};
    load->posted = false;
    plat_mutex_release(load->mutex);

    gui_image_t* image = load->gui != NULL ? load->image : NULL;
    if(image == NULL || pending.count == 0) {
        images_frames_free(&pending);
        return;
    }
    images_frames_t* frames = &image->frames;
    const size_t count = frames->count + pending.count;
    frames->width = pending.width;
    frames->height = pending.height;
    frames->pixels = pending.pixels;
    frames->frame_size = pending.frame_size;
    frames->frames = realloc(frames->frames, count * sizeof(uint8_t*));
    frames->durations = realloc(frames->durations, count * sizeof(float32_t));
    memcpy(frames->frames + frames->count, pending.frames, pending.count * sizeof(uint8_t*));
    memcpy(frames->durations + frames->count, pending.durations, pending.count * sizeof(float32_t));
    frames->count = count;
    image->textures = realloc(image->textures, count * sizeof(SDL_GPUTexture*));
    image->decoded = true;
    free(pending.frames);
    free(pending.durations);
}

static void gui_images_load_progress(void* ctx) {
    gui_images_take_frames(ctx);
}

typedef struct {
    job_t* job;
    gui_image_load_t* load;
} gui_image_stream_t;

// On the worker, hands each frame to the main thread as soon as it's decoded, like Python shows
// the first frame while decoding the rest
static bool gui_images_load_frame(
    void* ctx,
    const images_frames_t* frames,
    uint8_t* pixels,
    float32_t duration) {
    gui_image_stream_t* stream = ctx;
    gui_image_load_t* load = stream->load;
    if(frames->count == 0) {
        load->first_frame = plat_time_get_mono_ms();
    }
    if(job_is_cancelled(stream->job)) {
        free(pixels);
        return false;
    }
    if(frames->count < load->skip) {
        free(pixels);
        return true;
    }

    plat_mutex_acquire(load->mutex, PLAT_TIMEOUT_FOREVER);
    images_frames_t* pending = &load->pending;
    pending->width = frames->width;
    pending->height = frames->height;
    pending->pixels = frames->pixels;
    pending->frame_size = frames->frame_size;
    pending->frames = realloc(pending->frames, (pending->count + 1) * sizeof(uint8_t*));
    pending->durations = realloc(pending->durations, (pending->count + 1) * sizeof(float32_t));
    pending->frames[pending->count] = pixels;
    pending->durations[pending->count] = duration;
    pending->count++;
    const bool post = !load->posted;
    load->posted = true;
    plat_mutex_release(load->mutex);

    // Delivered before the job is done, the main thread runs them in order
    if(post) plat_run_soon(gui_images_load_progress, load);
    return true;
}

// The cache in the current format first, if images like this one are compressed as textures, then
// a cache left alone by compress replace
static void gui_images_load_work(job_t* job, void* ctx) {
    gui_image_load_t* load = ctx;
    gui_image_stream_t stream_ctx = {.job = job, .load = load};
    const images_stream_t stream = {.func = gui_images_load_frame, .ctx = &stream_ctx};
    images_frames_t info;
    const char* path = plat_path_cstr(load->path);
    const bool animation = images_file_is_animation(path);
    load->animation = animation;
    load->deferred = animation && load->animated && !load->gif_slot;
    const bool animated = load->animated && !load->deferred;
    if(load->cache != NULL && plat_path_is_file(load->cache) &&
       images_compress_texture(animation, load->preview, &load->compress)) {
        path = plat_path_cstr(load->cache);
        load->from_cache = true;
    } else if(images_is_cache(path)) {
        load->from_cache = true;
    } else {
        load->compress_kind = images_compress_kind(
            plat_path_name(load->path),
            animation,
            load->preview,
            &load->compress);
    }
    if(load->from_cache) {
        load->ok = images_decode_cache(path, animated, load->gpu, &stream, &info, load->error);
    } else if(images_is_python_cache(path)) {
        load->ok = images_decode_python_cache(
            path,
            animated,
            load->gpu,
            &stream,
            &info,
            load->error);
    } else {
        load->ok = images_decode(path, animated, &stream, &info, load->error);
    }
}

static void gui_images_start_queued(gui_t* gui);

static void gui_images_load_free(gui_image_load_t* load) {
    images_frames_free(&load->pending);
    plat_mutex_free(load->mutex);
    m_string_clear(load->error);
    if(load->cache != NULL) {
        plat_path_free(load->cache);
    }
    plat_path_free(load->path);
    free(load);
}

// Once decoded and uploaded, times since it was first wanted. Images loaded together are summed
// up in gui_images_burst_end().
static void gui_images_profile_log(gui_t* gui, gui_image_t* image) {
    gui_image_profile_t* profile = &image->profile;
    if(profile->decoded == 0 || image->load != NULL || image->uploaded < image->frames.count ||
       image->status != GUI_IMAGE_READY) {
        return;
    }
    const plat_time_ms_t queued = profile->queued;
    char what[48];
    if(image->preview > 0) {
        snprintf(what, sizeof(what), "Preview %zu of game %d", image->preview, image->id);
    } else {
        snprintf(what, sizeof(what), "Cover of game %d", image->id);
    }
    PLAT_LOG_D(
        PFX,
        "%s loaded from %s, %s %" PRIu32 "x%" PRIu32 " %zu frames: started +%" PRId64
        " ms, first frame +%" PRId64 " ms, shown +%" PRId64 " ms, decoded +%" PRId64
        " ms, uploaded +%" PRId64 " ms, waited %" PRId64 " ms for a GIF slot",
        what,
        profile->source,
        profile->animation ? "animated" : "still",
        image->frames.width,
        image->frames.height,
        image->frames.count,
        (int64_t)(profile->started - queued),
        (int64_t)(profile->first_frame - queued),
        (int64_t)(profile->shown - queued),
        (int64_t)(profile->decoded - queued),
        (int64_t)(plat_time_get_mono_ms() - queued),
        (int64_t)profile->gif_wait);
    gui->images->burst.loaded++;
    gui->images->burst.frames += image->frames.count;
    if(profile->animation) {
        gui->images->burst.animations++;
    }
    // Only logged once
    profile->decoded = 0;
}

// Compress replace deletes the rest once the cache works, retroactively like Python. Images shown
// from the original are compressed first, previews too unlike Python.
static void gui_images_loaded(gui_t* gui, gui_image_t* image, gui_image_load_t* load) {
    const game_id_t id = image->id;
    const char* name = plat_path_name(load->path);
    if(load->from_cache) {
        if(gui->app->settings->tex_compress_replace && load->cache != NULL &&
           plat_path_is_file(load->cache) && strcmp(name, plat_path_name(load->cache)) != 0) {
            if(load->preview) {
                app_game_preview_keep_only(gui->app, id, name, plat_path_name(load->cache));
            } else {
                app_game_cover_keep_only(gui->app, id, plat_path_name(load->cache));
            }
        }
    } else if(load->compress_kind != IMAGES_COMPRESS_NONE) {
        if(load->preview) {
            app_images_compress_preview_first(gui->app, id, name);
        } else {
            app_images_compress_first(gui->app, id);
        }
    }
}

static void gui_images_load_done(void* ctx, bool cancelled) {
    gui_image_load_t* load = ctx;
    gui_t* gui = load->gui;
    // The gui is gone
    if(gui == NULL) {
        gui_images_load_free(load);
        return;
    }
    gui->images->decoding--;
    if(load->gif_slot) {
        gui->images->gifs_decoding--;
    }
    gui_image_t* image = load->image;
    if(image != NULL && !cancelled && load->ok && load->deferred) {
        // Shows the first frame meanwhile, like Python shows it while decoding the rest
        gui_images_take_frames(load);
        image->load = NULL;
        if(image->profile.first_frame == 0) {
            image->profile.first_frame = load->first_frame;
        }
        image->profile.deferred = plat_time_get_mono_ms();
        gui_image_ptr_array_push_back(gui->images->gifs_queued, image);
        gui_images_load_free(load);
        gui_images_start_queued(gui);
        return;
    }
    if(image != NULL && !cancelled) {
        // Frames come before this, but just in case
        gui_images_take_frames(load);
        image->load = NULL;
        if(load->ok) {
            if(image->profile.first_frame == 0) {
                image->profile.first_frame = load->first_frame;
            }
            image->profile.decoded = plat_time_get_mono_ms();
            image->profile.animation = load->animation;
            image->profile.source = load->from_cache ? "cache" :
                                    images_is_python_cache(plat_path_cstr(load->path)) ?
                                                       "Python cache" :
                                                       "original";
            gui_images_loaded(gui, image, load);
            gui_images_profile_log(gui, image);
        } else {
            if(image->preview > 0) {
                PLAT_LOG_W(
                    PFX,
                    "Preview %zu of game %d: %s",
                    image->preview,
                    image->id,
                    m_string_get_cstr(load->error));
            } else {
                PLAT_LOG_W(PFX, "Cover of game %d: %s", image->id, m_string_get_cstr(load->error));
            }
            // Frames shown so far go too, it's broken like when none could be decoded
            gui_images_release_previous(gui, image);
            gui_images_release_textures(gui, image);
            if(image->decoded) {
                images_frames_free(&image->frames);
                image->decoded = false;
            }
            image->frame = 0;
            image->elapsed = 0.0f;
            image->status = GUI_IMAGE_ERROR;
            m_string_move(image->error, load->error);
            m_string_init(load->error);
        }
    }
    gui_images_load_free(load);
    gui_images_start_queued(gui);
}

// Animated images waiting for a GIF slot go first when there's one, the rest of the decode slots
// are left for other images like Python
static void gui_images_start_queued(gui_t* gui) {
    struct gui_images_t* images = gui->images;
    const settings_t* settings = gui->app->settings;
    const size_t max = (size_t)MAX(settings->image_decode_threads, 1);
    const size_t gifs_max = (size_t)MAX(settings->image_decode_gif_max, 1);
    while(images->decoding < max) {
        const bool gif = images->gifs_decoding + images->gifs_held < gifs_max &&
                         !gui_image_ptr_array_empty_p(images->gifs_queued);
        if(!gif && gui_image_ptr_array_empty_p(images->queued)) break;
        gui_image_t* image;
        gui_image_ptr_array_pop_at(&image, gif ? images->gifs_queued : images->queued, 0);
        plat_path_t* path = image->preview > 0 ?
                                app_game_preview_path(gui->app, image->id, image->preview - 1) :
                                app_game_cover_path(gui->app, image->id);
        if(path == NULL) {
            gui_images_release_previous(gui, image);
            image->status = GUI_IMAGE_MISSING;
            continue;
        }
        const images_compress_settings_t compress = app_images_compress_settings(gui->app);
        gui_image_load_t* load = malloc(sizeof(gui_image_load_t));
        load->gui = gui;
        load->image = image;
        load->path = path;
        load->preview = image->preview > 0;
        load->compress = compress;
        load->cache = NULL;
        if(compress.tex != TEX_COMPRESS_DISABLED && !load->preview) {
            load->cache = app_game_cache_path(gui->app, image->id, compress.tex);
        } else if(compress.tex != TEX_COMPRESS_DISABLED) {
            load->cache = app_game_preview_cache_path(
                gui->app,
                image->id,
                image->preview - 1,
                compress.tex);
        }
        load->gpu = images->gpu;
        load->from_cache = false;
        load->compress_kind = IMAGES_COMPRESS_NONE;
        load->animated = settings->play_gifs;
        load->gif_slot = gif;
        load->skip = gif ? image->frames.count : 0;
        load->deferred = false;
        load->first_frame = 0;
        load->animation = false;
        load->mutex = plat_mutex_alloc(PLAT_MUTEX_TYPE_NORMAL);
        load->pending = (images_frames_t){};
        load->posted = false;
        m_string_init(load->error);
        load->ok = false;
        image->load = load;
        const plat_time_ms_t now = plat_time_get_mono_ms();
        if(image->profile.started == 0) {
            image->profile.started = now;
        }
        if(gif) {
            image->profile.gif_wait += now - image->profile.deferred;
            images->gifs_decoding++;
        }
        images->decoding++;
        if(images->burst.start == 0) {
            images->burst.start = image->profile.queued;
        }
        load->job = jobs_submit(gui->app->jobs, gui_images_load_work, gui_images_load_done, load);
    }
}

// Previews don't change while shown, their files are named after their url
static uint32_t gui_images_version(gui_t* gui, game_id_t id, size_t preview) {
    return preview > 0 ? 0 : app_game_cover_version(gui->app, id);
}

static gui_image_t* gui_images_get(gui_t* gui, game_id_t id, size_t preview) {
    const gui_image_key_t key = gui_image_key(id, preview);
    gui_image_t** found = gui_image_dict_get(gui->images->images, key);
    if(found != NULL) return *found;
    gui_image_t* image = malloc(sizeof(gui_image_t));
    *image = (gui_image_t){.id = id, .preview = preview, .status = GUI_IMAGE_LOADING};
    m_string_init(image->error);
    image->version = gui_images_version(gui, id, preview);
    gui_image_dict_set_at(gui->images->images, key, image);
    return image;
}

static bool gui_images_is_loaded(const gui_image_t* image) {
    return image->load != NULL || image->decoded;
}

// Keeps showing the current one until the new one is uploaded
static void gui_images_reload(gui_t* gui, gui_image_t* image) {
    SDL_GPUTexture** previous = NULL;
    size_t previous_count = 0;
    ImVec2 previous_size = {};
    if(image->status == GUI_IMAGE_READY && image->uploaded > 0) {
        previous = image->textures;
        previous_count = image->uploaded;
        previous_size = (ImVec2){(float32_t)image->frames.width, (float32_t)image->frames.height};
        image->textures = NULL;
        image->uploaded = 0;
    } else if(image->previous != NULL) {
        previous = image->previous;
        previous_count = image->previous_count;
        previous_size = image->previous_size;
        image->previous = NULL;
        image->previous_count = 0;
    }
    gui_images_unload(gui, image);
    image->previous = previous;
    image->previous_count = previous_count;
    image->previous_size = previous_size;
    image->status = GUI_IMAGE_LOADING;
    m_string_reset(image->error);
}

images_gpu_formats_t gui_images_gpu_formats(gui_t* gui) {
    return gui->images->gpu;
}

void gui_images_reload_all(gui_t* gui) {
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        gui_images_reload(gui, pair->value);
    }
}

static gui_image_status_t gui_images_use_key(
    gui_t* gui,
    game_id_t id,
    size_t preview,
    const char** error) {
    // Until the covers are found, it's not known if it's missing
    if(!gui->app->images_loaded) return GUI_IMAGE_LOADING;
    gui_image_t* image = gui_images_get(gui, id, preview);
    image->used = true;
    const uint32_t version = gui_images_version(gui, id, preview);
    if(image->version != version) {
        gui_images_reload(gui, image);
        image->version = version;
    }
    // Shown instead of the cover like Python
    const char* compress_error = preview == 0 ? app_game_cover_error(gui->app, id) : NULL;
    if(compress_error != NULL) {
        if(error != NULL) {
            *error = compress_error;
        }
        return GUI_IMAGE_ERROR;
    }
    if(image->status == GUI_IMAGE_LOADING && !gui_images_is_loaded(image)) {
        if(image->profile.queued == 0) {
            image->profile.queued = plat_time_get_mono_ms();
        }
        gui_images_dequeue(gui, image);
        gui_image_ptr_array_push_back(gui->images->queued, image);
        gui->images->burst.max_queued = MAX(
            gui->images->burst.max_queued,
            gui_image_ptr_array_size(gui->images->queued));
        gui_images_start_queued(gui);
    }
    if(error != NULL) {
        *error = m_string_get_cstr(image->error);
    }
    if(image->previous != NULL) return GUI_IMAGE_READY;
    return image->status;
}

gui_image_status_t gui_images_use(gui_t* gui, game_id_t id, const char** error) {
    return gui_images_use_key(gui, id, 0, error);
}

gui_image_status_t gui_images_use_preview(
    gui_t* gui,
    game_id_t id,
    size_t index,
    const char** error) {
    return gui_images_use_key(gui, id, index + 1, error);
}

static SDL_GPUTexture* gui_images_texture_key(
    gui_t* gui,
    game_id_t id,
    size_t preview,
    ImVec2* size) {
    gui_image_t** found = gui_image_dict_get(gui->images->images, gui_image_key(id, preview));
    if(found == NULL) return NULL;
    gui_image_t* image = *found;
    if(image->previous != NULL) {
        *size = image->previous_size;
        return image->previous[0];
    }
    if(image->status != GUI_IMAGE_READY) return NULL;
    *size = (ImVec2){(float32_t)image->frames.width, (float32_t)image->frames.height};

    const settings_t* settings = gui->app->settings;
    const bool focused = gui->window == NULL ||
                         (SDL_GetWindowFlags(gui->window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const int32_t frame_count = ImGui_GetFrameCount();
    if(image->uploaded > 1 && settings->play_gifs && (focused || settings->play_gifs_unfocused) &&
       image->animated_frame_count != frame_count) {
        image->animated_frame_count = frame_count;
        image->elapsed += gui->io->DeltaTime;
        while(image->elapsed > image->frames.durations[image->frame]) {
            image->elapsed -= image->frames.durations[image->frame];
            image->frame = (image->frame + 1) % image->uploaded;
        }
    }
    return image->textures[MIN(image->frame, image->uploaded - 1)];
}

SDL_GPUTexture* gui_images_texture(gui_t* gui, game_id_t id, ImVec2* size) {
    return gui_images_texture_key(gui, id, 0, size);
}

SDL_GPUTexture* gui_images_texture_preview(gui_t* gui, game_id_t id, size_t index, ImVec2* size) {
    return gui_images_texture_key(gui, id, index + 1, size);
}

static SDL_GPUTextureFormat gui_images_texture_format(images_pixels_t pixels) {
    switch(pixels) {
    case IMAGES_PIXELS_RGBA32:
        break;
    case IMAGES_PIXELS_BC7:
        return SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
    case IMAGES_PIXELS_ASTC_6X6:
        return SDL_GPU_TEXTUREFORMAT_ASTC_6x6_UNORM;
    }
    return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
}

typedef struct {
    // Mapped from the first frame staged, NULL before
    uint8_t* mapped;
    uint32_t offset;
    plat_time_ms_t stop;
    bool first;
} gui_images_upload_t;

// Grown first if the frame is bigger than it
static bool gui_images_staging_map(gui_t* gui, gui_images_upload_t* upload, uint32_t size) {
    struct gui_images_t* images = gui->images;
    if(size > images->staging_size) {
        gui_images_staging_release(gui);
        const uint32_t staging_size = MAX(size, GUI_IMAGES_STAGING_SIZE);
        images->staging = SDL_CreateGPUTransferBuffer(
            gui->window_gpu,
            &(SDL_GPUTransferBufferCreateInfo){
                .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                .size = staging_size,
            });
        if(images->staging == NULL) {
            gui_perror("SDL_CreateGPUTransferBuffer()");
            return false;
        }
        images->staging_size = staging_size;
    }
    // Cycled if last frame's uploads still read from it
    upload->mapped = SDL_MapGPUTransferBuffer(gui->window_gpu, images->staging, true);
    if(upload->mapped == NULL) {
        gui_perror("SDL_MapGPUTransferBuffer()");
        return false;
    }
    upload->offset = 0;
    return true;
}

// The texture is only filled once flushed. NULL and full if the frame doesn't fit with the ones
// staged before it, NULL on errors.
static SDL_GPUTexture* gui_images_upload_frame(
    gui_t* gui,
    gui_images_upload_t* upload,
    const images_frames_t* frames,
    size_t index,
    bool* full) {
    *full = false;
    if(gui->window_gpu == NULL) {
        return (SDL_GPUTexture*)(uintptr_t)1;
    }
    const uint32_t size = (uint32_t)frames->frame_size;
    if(upload->mapped != NULL && size > gui->images->staging_size - upload->offset) {
        *full = true;
        return NULL;
    }
    if(upload->mapped == NULL && !gui_images_staging_map(gui, upload, size)) {
        return NULL;
    }
    SDL_GPUTexture* texture = SDL_CreateGPUTexture(
        gui->window_gpu,
        &(SDL_GPUTextureCreateInfo){
            .type = SDL_GPU_TEXTURETYPE_2D,
            .format = gui_images_texture_format(frames->pixels),
            .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
            .width = frames->width,
            .height = frames->height,
            .layer_count_or_depth = 1,
            .num_levels = 1,
        });
    if(texture == NULL) {
        gui_perror("SDL_CreateGPUTexture()");
        return NULL;
    }
    memcpy(upload->mapped + upload->offset, frames->frames[index], size);
    gui_images_staged_array_push_back(
        gui->images->staged,
        (gui_images_staged_t){
            .texture = texture,
            .offset = upload->offset,
            .width = frames->width,
            .height = frames->height,
        });
    const uint32_t end = upload->offset + size;
    const uint32_t aligned = (end + GUI_IMAGES_STAGING_ALIGN - 1) &
                             ~(GUI_IMAGES_STAGING_ALIGN - 1);
    upload->offset = MIN(aligned, gui->images->staging_size);
    return texture;
}

static void gui_images_upload_flush(gui_t* gui, gui_images_upload_t* upload) {
    struct gui_images_t* images = gui->images;
    if(upload->mapped == NULL) return;
    SDL_UnmapGPUTransferBuffer(gui->window_gpu, images->staging);
    upload->mapped = NULL;
    if(gui_images_staged_array_empty_p(images->staged)) return;
    SDL_GPUCommandBuffer* command_buffer = SDL_AcquireGPUCommandBuffer(gui->window_gpu);
    SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(command_buffer);
    for each(const gui_images_staged_t*, staged, gui_images_staged_array_t, images->staged) {
        SDL_UploadToGPUTexture(
            copy_pass,
            &(SDL_GPUTextureTransferInfo){
                .transfer_buffer = images->staging,
                .offset = staged->offset,
            },
            &(SDL_GPUTextureRegion){
                .texture = staged->texture,
                .w = staged->width,
                .h = staged->height,
                .d = 1,
            },
            false);
    }
    SDL_EndGPUCopyPass(copy_pass);
    SDL_SubmitGPUCommandBuffer(command_buffer);
    gui_images_staged_array_reset(images->staged);
}

SDL_GPUTexture* gui_images_logo(gui_t* gui) {
    const SDL_Surface* surface = gui->icons.logo;
    if(surface == NULL || gui->images->logo_tried) return gui->images->logo;
    gui->images->logo_tried = true;
    uint8_t* pixels = surface->pixels;
    const images_frames_t frames = {
        .width = (uint32_t)surface->w,
        .height = (uint32_t)surface->h,
        .pixels = IMAGES_PIXELS_RGBA32,
        .frames = &pixels,
        .frame_size = (size_t)surface->w * (size_t)surface->h * 4,
        .count = 1,
    };
    gui_images_upload_t upload = {};
    bool full;
    gui->images->logo = gui_images_upload_frame(gui, &upload, &frames, 0, &full);
    gui_images_upload_flush(gui, &upload);
    if(gui->images->burst.start == 0) {
        gui_images_staging_release(gui);
    }
    return gui->images->logo;
}

// Up to frames of the image, false once out of time
static bool gui_images_upload_image(
    gui_t* gui,
    gui_images_upload_t* upload,
    gui_image_t* image,
    size_t frames) {
    const size_t until = MIN(image->frames.count, frames);
    while(image->uploaded < until && (upload->first || plat_time_get_mono_ms() < upload->stop)) {
        upload->first = false;
        bool full;
        SDL_GPUTexture*
            texture = gui_images_upload_frame(gui, upload, &image->frames, image->uploaded, &full);
        if(full) return false;
        if(texture == NULL) {
            gui_images_release_previous(gui, image);
            image->status = GUI_IMAGE_ERROR;
            m_string_set_cstr(image->error, "Can't create the texture");
            break;
        }
        image->textures[image->uploaded++] = texture;
        // Shown from the first frame, like Python
        if(image->status == GUI_IMAGE_LOADING) {
            image->status = GUI_IMAGE_READY;
            image->profile.shown = plat_time_get_mono_ms();
        }
    }
    if(image->uploaded == image->frames.count) {
        gui_images_profile_log(gui, image);
        gui_images_release_previous(gui, image);
        for(size_t i = 0; i < image->frames.count; i++) {
            free(image->frames.frames[i]);
            image->frames.frames[i] = NULL;
        }
    }
    return plat_time_get_mono_ms() < upload->stop;
}

// First frames of all images before the rest of animated ones, so those don't hold back the others
static void gui_images_upload(gui_t* gui) {
    gui_images_upload_t upload = {
        .stop = plat_time_get_mono_ms() + GUI_IMAGES_UPLOAD_BUDGET_MS,
        .first = true,
    };
    bool more = true;
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        gui_image_t* image = pair->value;
        if(!image->decoded || image->uploaded > 0 || image->frames.count == 0) continue;
        more = gui_images_upload_image(gui, &upload, image, 1);
        if(!more) break;
    }
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        if(!more) break;
        gui_image_t* image = pair->value;
        if(!image->decoded || image->uploaded == image->frames.count) continue;
        more = gui_images_upload_image(gui, &upload, image, image->frames.count);
    }
    gui_images_upload_flush(gui, &upload);
}

static void gui_images_burst_end(gui_t* gui) {
    struct gui_images_t* images = gui->images;
    if(images->burst.start == 0) return;
    images->burst.compressing = images->burst.compressing || app_images_compressing(gui->app) > 0;
    if(images->decoding > 0 || !gui_image_ptr_array_empty_p(images->queued) ||
       !gui_image_ptr_array_empty_p(images->gifs_queued)) {
        return;
    }
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, images->images) {
        if(pair->value->uploaded < pair->value->frames.count) return;
    }
    PLAT_LOG_D(
        PFX,
        "Loaded %zu images (%zu animated, %zu frames) in %" PRId64
        " ms, up to %zu queued, %s compressing",
        images->burst.loaded,
        images->burst.animations,
        images->burst.frames,
        (int64_t)(plat_time_get_mono_ms() - images->burst.start),
        images->burst.max_queued,
        images->burst.compressing ? "while" : "not");
    images->burst = (typeof(images->burst)){};
    gui_images_staging_release(gui);
}

// Previews are only kept while the game's are loaded, like Python
static void gui_images_forget_previews(gui_t* gui) {
    gui_image_ptr_array_t forget;
    gui_image_ptr_array_init(forget);
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        gui_image_t* image = pair->value;
        if(image->preview > 0 && !image->used &&
           (gui->app->settings->unload_offscreen_images ||
            app_game_previews(gui->app, image->id) == NULL)) {
            gui_image_ptr_array_push_back(forget, image);
        }
    }
    for each(gui_image_t**, image, gui_image_ptr_array_t, forget) {
        gui_image_dict_erase(gui->images->images, gui_image_key((*image)->id, (*image)->preview));
        gui_image_free(gui, *image);
    }
    gui_image_ptr_array_clear(forget);
}

void gui_images_tick(gui_t* gui) {
    gui_images_forget_previews(gui);
    if(gui->app->settings->unload_offscreen_images) {
        for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
            gui_image_t* image = pair->value;
            if(!image->used && (gui_images_is_loaded(image) || image->status == GUI_IMAGE_READY ||
                                image->previous != NULL)) {
                gui_images_unload(gui, image);
                if(image->status == GUI_IMAGE_READY) {
                    image->status = GUI_IMAGE_LOADING;
                }
            }
        }
    }
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        pair->value->used = false;
    }
    // Settings and held slots can change, everything else starts them when it frees a slot
    gui_images_start_queued(gui);
    gui_images_upload(gui);
    gui_images_burst_end(gui);
}

void gui_images_unload_all(gui_t* gui) {
    if(!gui->app->settings->unload_offscreen_images) return;
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        gui_image_t* image = pair->value;
        gui_images_unload(gui, image);
        if(image->status == GUI_IMAGE_READY) {
            image->status = GUI_IMAGE_LOADING;
        }
    }
}

void gui_images_gifs_hold(gui_t* gui, size_t count) {
    gui->images->gifs_held = count;
}

size_t gui_images_uploaded(gui_t* gui, game_id_t id) {
    gui_image_t** found = gui_image_dict_get(gui->images->images, gui_image_key(id, 0));
    return found != NULL ? (*found)->uploaded : 0;
}
