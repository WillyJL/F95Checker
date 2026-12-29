#include "_images.h"

#include "images/decode.h"
#include "images/format.h"
#include "images/layout.h"
#include "window.h"

#define PFX "Gui"

// Of each frame spent uploading textures, so it's the same each second at any refresh rate. At
// least one band is uploaded.
#define GUI_IMAGES_UPLOAD_SHARE     0.25
#define GUI_IMAGES_UPLOAD_MIN_NS    (1 * SDL_NS_PER_MS)
#define GUI_IMAGES_UPLOAD_MAX_NS    (8 * SDL_NS_PER_MS)
// Big frames are uploaded in bands of rows this big for each ms of the budget, small enough to be
// copied in a fraction of it, so one doesn't take up a whole frame
#define GUI_IMAGES_BAND_SIZE_PER_MS (1024 * 1024)
// Shared by the textures uploaded in a frame, grown if a single row is bigger
#define GUI_IMAGES_STAGING_SIZE     (16 * 1024 * 1024)
// D3D12 copies from unaligned offsets through a temporary buffer
#define GUI_IMAGES_STAGING_ALIGN    512
// Animations decode up to this many seconds ahead of where they play, then wait for a GIF slot
// again once they're down to the min, so all shown ones start playing soon and keep playing
#define GUI_IMAGES_AHEAD_MIN_S      1.0f
#define GUI_IMAGES_AHEAD_MAX_S      3.0f
// The first part after the first frame is shorter, so others waiting for a slot start playing sooner
#define GUI_IMAGES_AHEAD_FIRST_S    1.5f
// Released after not being used for this long
#define GUI_IMAGES_STAGING_IDLE_MS  1000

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
    // When the first rows of a big one were shown, before the rest of its first frame
    plat_time_ms_t first_rows;
    plat_time_ms_t shown;
    plat_time_ms_t decoded;
    plat_time_ms_t gif_wait;
    // When it started waiting for a GIF slot after its first frame
    plat_time_ms_t deferred;
    const char* source;
    bool animation;
    // Parts it was decoded in
    size_t parts;
    // When it first moved past its first frame
    plat_time_ms_t playing;
    // Seconds it was shown waiting for its next frame to be decoded, once playing
    float32_t stalled;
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
    // The next frame while its bands are uploaded, and how many rows of blocks it has so far
    SDL_GPUTexture* partial;
    uint32_t partial_rows;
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

M_ARRAY_DEF(gui_image_load_ptr_array, gui_image_load_t*, M_PTR_OPLIST)
#define M_OPL_gui_image_load_ptr_array_t() M_ARRAY_OPLIST(gui_image_load_ptr_array, M_PTR_OPLIST)

typedef struct {
    SDL_GPUTexture* texture;
    uint32_t offset;
    uint32_t y;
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
    // Animated images with frames left to decode, waiting for a GIF slot without taking a decode
    // slot meanwhile. Found while loading their first frame, Python knew before decoding.
    gui_image_ptr_array_t gifs_queued;
    // Of the decoding ones, limited by image_decode_gif_max like Python
    size_t gifs_decoding;
    // Counted as decoding, for tests
    size_t gifs_held;
    // Of unloaded images, their jobs are still running and are told when the gui is gone
    gui_image_load_ptr_array_t cancelled;
    // Games are checked for ones deleted or moved to another id when it changes
    uint32_t games_generation;
    images_gpu_formats_t gpu;
    // Kept between frames while loading
    SDL_GPUTransferBuffer* staging;
    uint32_t staging_size;
    plat_time_ms_t staging_used;
    // Copied into the staging buffer this frame, uploaded once it's unmapped
    gui_images_staged_array_t staged;
    // Uploaded when first shown, only tried once
    SDL_GPUTexture* logo;
    bool logo_tried;
    // From the first load to when all images wanted are shown, for the debug log. Animations
    // decoding the rest of their frames don't hold it up.
    struct {
        plat_time_ms_t start;
        size_t shown;
        size_t max_queued;
        bool compressing;
    } burst;
};

// Until all frames are decoded, in parts for animations. Outlives the image if it's unloaded while
// decoding.
struct gui_image_load_t {
    gui_t* gui;
    gui_image_t* image;
    // Decoding a part, NULL while waiting for the next one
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
    // Granted to decode more than the first frame of an animated image
    bool gif_slot;
    // Seconds of frames to decode in this part, after at least one
    float32_t part;
    // Opened by the first part
    images_decoder_t* decoder;
    // Set by the worker
    bool finished;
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
    gui_image_load_ptr_array_init(gui->images->cancelled);
    gui->images->games_generation = gui->app->games_generation;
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
    if(image->partial != NULL && gui->window_gpu != NULL) {
        SDL_ReleaseGPUTexture(gui->window_gpu, image->partial);
    }
    image->partial = NULL;
    image->partial_rows = 0;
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
static void gui_images_load_free(gui_image_load_t* load);

static void gui_images_unload(gui_t* gui, gui_image_t* image) {
    if(image->load != NULL && image->load->job != NULL) {
        image->load->image = NULL;
        job_cancel(image->load->job);
        gui_image_load_ptr_array_push_back(gui->images->cancelled, image->load);
    } else if(image->load != NULL) {
        gui_images_load_free(image->load);
    }
    image->load = NULL;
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
    for each(gui_image_load_t**, load, gui_image_load_ptr_array_t, gui->images->cancelled) {
        (*load)->gui = NULL;
    }
    gui_image_load_ptr_array_clear(gui->images->cancelled);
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

// On the worker, hands each frame to the main thread as soon as it's decoded, like Python shows
// the first frame while decoding the rest
static void gui_images_load_frame(gui_image_load_t* load, uint8_t* pixels, float32_t duration) {
    const images_frames_t* info = images_decoder_info(load->decoder);
    if(info->count == 1) {
        load->first_frame = plat_time_get_mono_ms();
    }
    plat_mutex_acquire(load->mutex, PLAT_TIMEOUT_FOREVER);
    images_frames_t* pending = &load->pending;
    pending->width = info->width;
    pending->height = info->height;
    pending->pixels = info->pixels;
    pending->frame_size = info->frame_size;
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
}

// The cache in the current format first, if images like this one are compressed as textures, then
// a cache left alone by compress replace
static images_decoder_t* gui_images_load_open(gui_image_load_t* load) {
    const char* path = plat_path_cstr(load->path);
    const bool animation = images_file_is_animation(path);
    load->animation = animation;
    images_source_t source = IMAGES_SOURCE_ORIGINAL;
    if(load->cache != NULL && plat_path_is_file(load->cache) &&
       images_compress_texture(animation, load->preview, &load->compress)) {
        path = plat_path_cstr(load->cache);
        source = IMAGES_SOURCE_CACHE;
        load->from_cache = true;
    } else if(images_is_cache(path)) {
        source = IMAGES_SOURCE_CACHE;
        load->from_cache = true;
    } else {
        load->compress_kind = images_compress_kind(
            plat_path_name(load->path),
            animation,
            load->preview,
            &load->compress);
        if(images_is_python_cache(path)) {
            source = IMAGES_SOURCE_PYTHON_CACHE;
        }
    }
    return images_decoder_open(path, source, load->animated, load->gpu, load->error);
}

// A part of an animation, everything otherwise
static void gui_images_load_work(job_t* job, void* ctx) {
    gui_image_load_t* load = ctx;
    if(load->decoder == NULL) {
        load->decoder = gui_images_load_open(load);
        if(load->decoder == NULL) {
            load->ok = false;
            load->finished = true;
            return;
        }
    }
    const bool parts = load->animated && load->animation;
    float32_t decoded = 0.0f;
    load->ok = true;
    while(!job_is_cancelled(job)) {
        if(parts && decoded > 0.0f && (!load->gif_slot || decoded >= load->part)) return;
        float32_t duration;
        uint8_t* pixels = images_decoder_next(load->decoder, &duration, load->error);
        if(pixels == NULL) {
            load->ok = m_string_empty_p(load->error);
            break;
        }
        gui_images_load_frame(load, pixels, duration);
        decoded += duration;
    }
    load->finished = true;
}

static void gui_images_start_queued(gui_t* gui);

static void gui_images_load_free(gui_image_load_t* load) {
    images_decoder_close(load->decoder);
    images_frames_free(&load->pending);
    plat_mutex_free(load->mutex);
    m_string_clear(load->error);
    if(load->cache != NULL) {
        plat_path_free(load->cache);
    }
    plat_path_free(load->path);
    free(load);
}

// Once decoded and uploaded, times since it was first wanted
static void gui_images_profile_log(gui_image_t* image) {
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
    char first_rows[32] = "";
    if(profile->first_rows != 0) {
        snprintf(
            first_rows,
            sizeof(first_rows),
            ", first rows +%" PRId64 " ms",
            (int64_t)(profile->first_rows - queued));
    }
    char animation[160] = "";
    if(profile->animation) {
        char playing[32] = "not played yet";
        if(profile->playing != 0) {
            snprintf(
                playing,
                sizeof(playing),
                "playing +%" PRId64 " ms",
                (int64_t)(profile->playing - queued));
        }
        snprintf(
            animation,
            sizeof(animation),
            ", waited %" PRId64 " ms for a GIF slot, %s, stalled %" PRId64 " ms, %zu parts",
            (int64_t)profile->gif_wait,
            playing,
            (int64_t)(profile->stalled * 1000.0f),
            profile->parts);
    }
    PLAT_LOG_D(
        PFX,
        "%s loaded from %s, %s %" PRIu32 "x%" PRIu32 " %zu frames: started +%" PRId64
        " ms, first frame +%" PRId64 " ms%s, shown +%" PRId64 " ms, decoded +%" PRId64
        " ms, uploaded +%" PRId64 " ms%s",
        what,
        profile->source,
        profile->animation ? "animated" : "still",
        image->frames.width,
        image->frames.height,
        image->frames.count,
        (int64_t)(profile->started - queued),
        (int64_t)(profile->first_frame - queued),
        first_rows,
        (int64_t)(profile->shown - queued),
        (int64_t)(profile->decoded - queued),
        (int64_t)(plat_time_get_mono_ms() - queued),
        animation);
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
    load->job = NULL;
    // The gui is gone
    if(gui == NULL) {
        gui_images_load_free(load);
        return;
    }
    if(load->image == NULL) {
        for(size_t i = 0; i < gui_image_load_ptr_array_size(gui->images->cancelled); i++) {
            if(*gui_image_load_ptr_array_get(gui->images->cancelled, i) == load) {
                gui_image_load_ptr_array_erase(gui->images->cancelled, i);
                break;
            }
        }
    }
    gui->images->decoding--;
    if(load->gif_slot) {
        gui->images->gifs_decoding--;
    }
    gui_image_t* image = load->image;
    if(image != NULL && !cancelled && !load->finished) {
        // Shows what it has meanwhile, like Python shows the first frame while decoding the rest
        gui_images_take_frames(load);
        if(image->profile.first_frame == 0) {
            image->profile.first_frame = load->first_frame;
        }
        if(image->profile.parts == 1) {
            image->profile.deferred = plat_time_get_mono_ms();
        }
        gui_image_ptr_array_push_back(gui->images->gifs_queued, image);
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
            gui_images_profile_log(image);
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
    } else if(image != NULL) {
        image->load = NULL;
    }
    gui_images_load_free(load);
    gui_images_start_queued(gui);
}

// Seconds of decoded frames from where it's playing
static float32_t gui_images_ahead(const gui_image_t* image) {
    float32_t ahead = -image->elapsed;
    for(size_t i = image->frame; i < image->frames.count; i++) {
        ahead += image->frames.durations[i];
    }
    return ahead;
}

// The animation closest to running out of frames, if one is
static bool gui_images_gif_next(gui_t* gui, size_t* index, float32_t* ahead) {
    bool found = false;
    for(size_t i = 0; i < gui_image_ptr_array_size(gui->images->gifs_queued); i++) {
        const float32_t image_ahead = gui_images_ahead(
            *gui_image_ptr_array_get(gui->images->gifs_queued, i));
        if(image_ahead < GUI_IMAGES_AHEAD_MIN_S && (!found || image_ahead < *ahead)) {
            found = true;
            *index = i;
            *ahead = image_ahead;
        }
    }
    return found;
}

static gui_image_load_t* gui_images_load_init(gui_t* gui, gui_image_t* image, plat_path_t* path) {
    const images_compress_settings_t compress = app_images_compress_settings(gui->app);
    gui_image_load_t* load = malloc(sizeof(gui_image_load_t));
    *load = (gui_image_load_t){
        .gui = gui,
        .image = image,
        .path = path,
        .gpu = gui->images->gpu,
        .animated = gui->app->settings->play_gifs,
        .preview = image->preview > 0,
        .compress = compress,
        .compress_kind = IMAGES_COMPRESS_NONE,
        .mutex = plat_mutex_alloc(PLAT_MUTEX_TYPE_NORMAL),
    };
    if(compress.tex != TEX_COMPRESS_DISABLED && !load->preview) {
        load->cache = app_game_cache_path(gui->app, image->id, compress.tex);
    } else if(compress.tex != TEX_COMPRESS_DISABLED) {
        load->cache = app_game_preview_cache_path(
            gui->app,
            image->id,
            image->preview - 1,
            compress.tex);
    }
    m_string_init(load->error);
    return load;
}

// Animations running out of frames go first when there's a GIF slot, the rest of the decode slots
// are left for other images like Python
static void gui_images_start_queued(gui_t* gui) {
    struct gui_images_t* images = gui->images;
    const settings_t* settings = gui->app->settings;
    const size_t max = (size_t)MAX(settings->image_decode_threads, 1);
    const size_t gifs_max = (size_t)MAX(settings->image_decode_gif_max, 1);
    while(images->decoding < max) {
        size_t index = 0;
        float32_t ahead = 0.0f;
        const bool gif = images->gifs_decoding + images->gifs_held < gifs_max &&
                         gui_images_gif_next(gui, &index, &ahead);
        if(!gif && gui_image_ptr_array_empty_p(images->queued)) break;
        gui_image_t* image;
        gui_image_ptr_array_pop_at(&image, gif ? images->gifs_queued : images->queued, index);
        const plat_time_ms_t now = plat_time_get_mono_ms();
        if(gif) {
            if(image->profile.parts == 1) {
                image->profile.gif_wait = now - image->profile.deferred;
            }
            image->load->part = (image->profile.parts == 1 ? GUI_IMAGES_AHEAD_FIRST_S :
                                                             GUI_IMAGES_AHEAD_MAX_S) -
                                ahead;
            images->gifs_decoding++;
        } else {
            plat_path_t* path = image->preview > 0 ?
                                    app_game_preview_path(gui->app, image->id, image->preview - 1) :
                                    app_game_cover_path(gui->app, image->id);
            if(path == NULL) {
                gui_images_release_previous(gui, image);
                image->status = GUI_IMAGE_MISSING;
                continue;
            }
            image->load = gui_images_load_init(gui, image, path);
            if(image->profile.started == 0) {
                image->profile.started = now;
            }
        }
        gui_image_load_t* load = image->load;
        load->gif_slot = gif;
        image->profile.parts++;
        images->decoding++;
        if(!gif && images->burst.start == 0) {
            images->burst.start = image->profile.queued;
        }
        load->job = jobs_submit(gui->app->jobs, gui_images_load_work, gui_images_load_done, load);
    }
}

// A refresh can change the urls of the previews while they're shown, moving others to their index
static uint32_t gui_images_version(gui_t* gui, game_id_t id, size_t preview) {
    if(preview == 0) return app_game_cover_version(gui->app, id);
    const app_previews_t* previews = app_game_previews(gui->app, id);
    if(previews == NULL || preview > app_preview_ptr_array_size(previews->items)) return 0;
    const app_preview_t* item = *app_preview_ptr_array_cget(previews->items, preview - 1);
    return (uint32_t)m_string_hash(item->url);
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

gui_images_pace_t gui_images_upload_pace(float32_t refresh_rate) {
    const uint64_t budget_ns = CLAMP(
        (uint64_t)((double)gui_window_frame_ns(refresh_rate) * GUI_IMAGES_UPLOAD_SHARE),
        GUI_IMAGES_UPLOAD_MIN_NS,
        GUI_IMAGES_UPLOAD_MAX_NS);
    return (gui_images_pace_t){
        .budget_ns = budget_ns,
        .band_size = (uint32_t)(budget_ns * GUI_IMAGES_BAND_SIZE_PER_MS / SDL_NS_PER_MS),
    };
}

// Pixel rows in each row of blocks, which the frames are made of
static uint32_t gui_images_block_height(images_pixels_t pixels) {
    switch(pixels) {
    case IMAGES_PIXELS_RGBA32:
        break;
    case IMAGES_PIXELS_BC7:
        return 4;
    case IMAGES_PIXELS_ASTC_6X6:
        return 6;
    }
    return 1;
}

// The bands of the first frame uploaded so far, from the top like browsers show them
static SDL_GPUTexture* gui_images_texture_partial(
    gui_image_t* image,
    ImVec2* size,
    float32_t* loaded) {
    if(loaded == NULL || image->status != GUI_IMAGE_LOADING || image->uploaded > 0 ||
       image->partial == NULL || image->partial_rows == 0) {
        return NULL;
    }
    const uint32_t height = image->frames.height;
    const uint32_t rows = MIN(
        image->partial_rows * gui_images_block_height(image->frames.pixels),
        height);
    *size = (ImVec2){(float32_t)image->frames.width, (float32_t)height};
    // Half a row short, so filtering doesn't blend in the rows that aren't there yet
    *loaded = ((float32_t)rows - 0.5f) / (float32_t)height;
    return image->partial;
}

static SDL_GPUTexture* gui_images_texture_key(
    gui_t* gui,
    game_id_t id,
    size_t preview,
    ImVec2* size,
    float32_t* loaded) {
    gui_image_t** found = gui_image_dict_get(gui->images->images, gui_image_key(id, preview));
    if(found == NULL) return NULL;
    gui_image_t* image = *found;
    if(loaded != NULL) {
        *loaded = 1.0f;
    }
    if(image->previous != NULL) {
        *size = image->previous_size;
        return image->previous[0];
    }
    if(image->status != GUI_IMAGE_READY) return gui_images_texture_partial(image, size, loaded);
    *size = (ImVec2){(float32_t)image->frames.width, (float32_t)image->frames.height};

    const settings_t* settings = gui->app->settings;
    const bool focused = gui->window == NULL ||
                         (SDL_GetWindowFlags(gui->window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const int32_t frame_count = ImGui_GetFrameCount();
    // Waits on the last frame for the next ones while loading, instead of looping what it has
    const bool complete = image->load == NULL && image->uploaded == image->frames.count;
    if((image->uploaded > 1 || !complete) && settings->play_gifs &&
       (focused || settings->play_gifs_unfocused) && image->animated_frame_count != frame_count) {
        image->animated_frame_count = frame_count;
        image->elapsed += gui->io->DeltaTime;
        while(image->elapsed > image->frames.durations[image->frame]) {
            if(!complete && image->frame + 1 >= image->uploaded) {
                if(image->profile.playing != 0) {
                    image->profile.stalled += image->elapsed -
                                              image->frames.durations[image->frame];
                }
                image->elapsed = image->frames.durations[image->frame];
                break;
            }
            image->elapsed -= image->frames.durations[image->frame];
            image->frame = (image->frame + 1) % image->uploaded;
            if(image->profile.playing == 0) {
                image->profile.playing = plat_time_get_mono_ms();
            }
        }
    }
    return image->textures[MIN(image->frame, image->uploaded - 1)];
}

SDL_GPUTexture* gui_images_texture(gui_t* gui, game_id_t id, ImVec2* size, float32_t* loaded) {
    return gui_images_texture_key(gui, id, 0, size, loaded);
}

SDL_GPUTexture* gui_images_texture_preview(
    gui_t* gui,
    game_id_t id,
    size_t index,
    ImVec2* size,
    float32_t* loaded) {
    return gui_images_texture_key(gui, id, index + 1, size, loaded);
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
    uint64_t stop;
    uint32_t band_size;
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

typedef enum {
    GUI_IMAGES_BAND_PART,
    GUI_IMAGES_BAND_DONE,
    // Doesn't fit with the bands staged before it
    GUI_IMAGES_BAND_FULL,
    GUI_IMAGES_BAND_ERROR,
} gui_images_band_t;

// Stages the next rows of the frame into texture, created with the first. The texture is only
// filled once flushed.
static gui_images_band_t gui_images_upload_band(
    gui_t* gui,
    gui_images_upload_t* upload,
    const images_frames_t* frames,
    size_t index,
    SDL_GPUTexture** texture,
    uint32_t* rows) {
    if(gui->window_gpu == NULL) {
        *texture = (SDL_GPUTexture*)(uintptr_t)1;
        return GUI_IMAGES_BAND_DONE;
    }
    const uint32_t block_height = gui_images_block_height(frames->pixels);
    const uint32_t total_rows = (frames->height + block_height - 1) / block_height;
    const uint32_t row_size = (uint32_t)(frames->frame_size / total_rows);
    uint32_t count = MIN(total_rows - *rows, MAX(upload->band_size / row_size, 1));
    if(upload->mapped != NULL) {
        count = MIN(count, (gui->images->staging_size - upload->offset) / row_size);
        if(count == 0) return GUI_IMAGES_BAND_FULL;
    } else if(!gui_images_staging_map(gui, upload, count * row_size)) {
        return GUI_IMAGES_BAND_ERROR;
    }
    if(*texture == NULL) {
        *texture = SDL_CreateGPUTexture(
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
        if(*texture == NULL) {
            gui_perror("SDL_CreateGPUTexture()");
            return GUI_IMAGES_BAND_ERROR;
        }
    }
    const uint32_t size = count * row_size;
    memcpy(upload->mapped + upload->offset, frames->frames[index] + (size_t)*rows * row_size, size);
    const uint32_t y = *rows * block_height;
    gui_images_staged_array_push_back(
        gui->images->staged,
        (gui_images_staged_t){
            .texture = *texture,
            .offset = upload->offset,
            .y = y,
            .width = frames->width,
            .height = MIN(count * block_height, frames->height - y),
        });
    const uint32_t end = upload->offset + size;
    const uint32_t aligned = (end + GUI_IMAGES_STAGING_ALIGN - 1) &
                             ~(GUI_IMAGES_STAGING_ALIGN - 1);
    upload->offset = MIN(aligned, gui->images->staging_size);
    *rows += count;
    return *rows == total_rows ? GUI_IMAGES_BAND_DONE : GUI_IMAGES_BAND_PART;
}

static void gui_images_upload_flush(gui_t* gui, gui_images_upload_t* upload) {
    struct gui_images_t* images = gui->images;
    if(upload->mapped == NULL) return;
    images->staging_used = plat_time_get_mono_ms();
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
                .y = staged->y,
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
    gui_images_upload_t upload = {.band_size = gui_images_upload_pace(0.0f).band_size};
    SDL_GPUTexture* texture = NULL;
    uint32_t rows = 0;
    gui_images_band_t band;
    do {
        band = gui_images_upload_band(gui, &upload, &frames, 0, &texture, &rows);
        if(band == GUI_IMAGES_BAND_FULL) {
            gui_images_upload_flush(gui, &upload);
        }
    } while(band == GUI_IMAGES_BAND_PART || band == GUI_IMAGES_BAND_FULL);
    gui_images_upload_flush(gui, &upload);
    if(band == GUI_IMAGES_BAND_DONE) {
        gui->images->logo = texture;
    } else if(texture != NULL) {
        SDL_ReleaseGPUTexture(gui->window_gpu, texture);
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
    while(image->uploaded < until && (upload->first || SDL_GetTicksNS() < upload->stop)) {
        upload->first = false;
        const gui_images_band_t band = gui_images_upload_band(
            gui,
            upload,
            &image->frames,
            image->uploaded,
            &image->partial,
            &image->partial_rows);
        if(band == GUI_IMAGES_BAND_FULL) return false;
        if(band == GUI_IMAGES_BAND_PART) {
            if(image->uploaded == 0 && image->profile.first_rows == 0) {
                image->profile.first_rows = plat_time_get_mono_ms();
            }
            continue;
        }
        if(band == GUI_IMAGES_BAND_ERROR) {
            gui_images_release_previous(gui, image);
            image->status = GUI_IMAGE_ERROR;
            m_string_set_cstr(image->error, "Can't create the texture");
            break;
        }
        image->textures[image->uploaded++] = image->partial;
        image->partial = NULL;
        image->partial_rows = 0;
        // Shown from the first frame, like Python
        if(image->status == GUI_IMAGE_LOADING) {
            image->status = GUI_IMAGE_READY;
            image->profile.shown = plat_time_get_mono_ms();
            if(gui->images->burst.start != 0) {
                gui->images->burst.shown++;
            }
        }
    }
    if(image->uploaded == image->frames.count) {
        gui_images_profile_log(image);
        gui_images_release_previous(gui, image);
        for(size_t i = 0; i < image->frames.count; i++) {
            free(image->frames.frames[i]);
            image->frames.frames[i] = NULL;
        }
    }
    return SDL_GetTicksNS() < upload->stop;
}

// First frames of all images before the rest of animated ones, so those don't hold back the others
static void gui_images_upload(gui_t* gui) {
    const gui_images_pace_t pace = gui_images_upload_pace(gui->window_state.refresh_rate);
    gui_images_upload_t upload = {
        .stop = SDL_GetTicksNS() + pace.budget_ns,
        .band_size = pace.band_size,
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
    if(images->decoding > images->gifs_decoding || !gui_image_ptr_array_empty_p(images->queued)) {
        return;
    }
    size_t animations = 0;
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, images->images) {
        if(pair->value->decoded && pair->value->uploaded == 0) return;
        animations += pair->value->load != NULL;
    }
    PLAT_LOG_D(
        PFX,
        "Showed %zu images in %" PRId64
        " ms, %zu animations still decoding, up to %zu queued, %s compressing",
        images->burst.shown,
        (int64_t)(plat_time_get_mono_ms() - images->burst.start),
        animations,
        images->burst.max_queued,
        images->burst.compressing ? "while" : "not");
    images->burst = (typeof(images->burst)){};
}

// Previews are kept until the game's are unloaded, like Python. Images of games that were deleted or
// moved to another id would never be shown again.
static void gui_images_forget(gui_t* gui) {
    const bool games_changed = gui->images->games_generation != gui->app->games_generation;
    gui->images->games_generation = gui->app->games_generation;
    gui_image_ptr_array_t forget;
    gui_image_ptr_array_init(forget);
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        gui_image_t* image = pair->value;
        const bool preview = image->preview > 0 && !image->used &&
                             app_game_previews(gui->app, image->id) == NULL;
        if(preview || (games_changed && game_ptr_dict_get(gui->app->games, image->id) == NULL)) {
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
    gui_images_forget(gui);
    // Previews scrolled away stay, so the gallery doesn't change size as they load again
    if(gui->app->settings->unload_offscreen_images) {
        for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
            gui_image_t* image = pair->value;
            if(!image->used && image->preview == 0 &&
               (gui_images_is_loaded(image) || image->status == GUI_IMAGE_READY ||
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
    if(gui->images->staging != NULL &&
       plat_time_get_mono_ms() - gui->images->staging_used > GUI_IMAGES_STAGING_IDLE_MS) {
        gui_images_staging_release(gui);
    }
    gui_images_burst_end(gui);
}

void gui_images_unload_all(gui_t* gui) {
    if(!gui->app->settings->unload_offscreen_images) return;
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        gui_image_t* image = pair->value;
        if(image->preview > 0) continue;
        gui_images_unload(gui, image);
        if(image->status == GUI_IMAGE_READY) {
            image->status = GUI_IMAGE_LOADING;
        }
    }
}

void gui_images_gifs_hold(gui_t* gui, size_t count) {
    gui->images->gifs_held = count;
}

float32_t gui_images_stalled(gui_t* gui, game_id_t id) {
    gui_image_t** found = gui_image_dict_get(gui->images->images, gui_image_key(id, 0));
    return found != NULL ? (*found)->profile.stalled : 0.0f;
}

void gui_images_gpu_formats_set(gui_t* gui, images_gpu_formats_t formats) {
    gui->images->gpu = formats;
}

uint32_t gui_images_staging_size(gui_t* gui) {
    return gui->images->staging_size;
}

size_t gui_images_uploaded(gui_t* gui, game_id_t id) {
    gui_image_t** found = gui_image_dict_get(gui->images->images, gui_image_key(id, 0));
    return found != NULL ? (*found)->uploaded : 0;
}
