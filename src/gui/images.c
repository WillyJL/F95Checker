#include "images.h"

#include "images/decode.h"
#include "images/layout.h"

#define PFX "Gui"

// Spent uploading textures each frame, at least one is uploaded
#define GUI_IMAGES_UPLOAD_BUDGET_MS 4

typedef struct gui_image_load_t gui_image_load_t;

// Covers are 0, previews their index + 1
typedef uint64_t gui_image_key_t;

static gui_image_key_t gui_image_key(game_id_t id, size_t preview) {
    return (uint64_t)(uint32_t)id | (uint64_t)preview << 32;
}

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
} gui_image_t;

M_DICT_DEF2(gui_image_dict, gui_image_key_t, M_BASIC_OPLIST, gui_image_t*, M_PTR_OPLIST)
#define M_OPL_gui_image_dict_t() M_DICT_OPLIST(gui_image_dict, M_BASIC_OPLIST, M_PTR_OPLIST)

M_ARRAY_DEF(gui_image_ptr_array, gui_image_t*, M_PTR_OPLIST)
#define M_OPL_gui_image_ptr_array_t() M_ARRAY_OPLIST(gui_image_ptr_array, M_PTR_OPLIST)

struct gui_images_t {
    gui_image_dict_t images;
    // Waiting for a free decode slot, in order of use
    gui_image_ptr_array_t queued;
    size_t decoding;
    images_gpu_formats_t gpu;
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
    bool from_cache;
    images_frames_t frames;
    m_string_t error;
    bool ok;
};

void gui_images_init(gui_t* gui) {
    gui->images = malloc(sizeof(struct gui_images_t));
    gui_image_dict_init(gui->images->images);
    gui_image_ptr_array_init(gui->images->queued);
    gui->images->decoding = 0;
    gui->images->gpu = (images_gpu_formats_t){};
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

static void gui_images_dequeue(gui_t* gui, gui_image_t* image) {
    gui_image_ptr_array_ptr queued = gui->images->queued;
    for(size_t i = 0; i < gui_image_ptr_array_size(queued); i++) {
        if(*gui_image_ptr_array_get(queued, i) == image) {
            gui_image_ptr_array_erase(queued, i);
            return;
        }
    }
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
    free(gui->images);
}

// The cache in the current format first, then a cache left alone by compress replace
static void gui_images_load_work(job_t* job, void* ctx) {
    UNUSED(job);
    gui_image_load_t* load = ctx;
    const char* path = plat_path_cstr(load->path);
    if(load->cache != NULL && plat_path_is_file(load->cache)) {
        path = plat_path_cstr(load->cache);
        load->from_cache = true;
    } else if(images_is_cache(path)) {
        load->from_cache = true;
    }
    if(load->from_cache) {
        load->ok = images_decode_cache(path, load->animated, load->gpu, &load->frames, load->error);
    } else if(images_is_python_cache(path)) {
        load->ok = images_decode_python_cache(
            path,
            load->animated,
            load->gpu,
            &load->frames,
            load->error);
    } else {
        load->ok = images_decode(path, load->animated, &load->frames, load->error);
    }
}

static void gui_images_start_queued(gui_t* gui);

static void gui_images_load_free(gui_image_load_t* load) {
    if(load->ok) {
        images_frames_free(&load->frames);
    }
    m_string_clear(load->error);
    if(load->cache != NULL) {
        plat_path_free(load->cache);
    }
    plat_path_free(load->path);
    free(load);
}

// Compress replace deletes the rest once the cache works, retroactively like Python. Covers shown
// from the original are compressed first.
static void gui_images_loaded(gui_t* gui, gui_image_t* image, gui_image_load_t* load) {
    // Previews aren't compressed like Python
    if(image->preview > 0) return;
    const game_id_t id = image->id;
    const settings_t* settings = gui->app->settings;
    if(load->from_cache) {
        if(settings->tex_compress_replace && load->cache != NULL &&
           plat_path_is_file(load->cache) &&
           strcmp(plat_path_name(load->path), plat_path_name(load->cache)) != 0) {
            app_game_cover_keep_only(gui->app, id, plat_path_name(load->cache));
        }
    } else if(settings->tex_compress != TEX_COMPRESS_DISABLED) {
        app_images_compress_first(gui->app, id);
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
    gui_image_t* image = load->image;
    if(image != NULL && !cancelled) {
        image->load = NULL;
        if(load->ok) {
            image->frames = load->frames;
            load->frames = (images_frames_t){};
            image->decoded = true;
            image->textures = calloc(image->frames.count, sizeof(SDL_GPUTexture*));
            gui_images_loaded(gui, image, load);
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
            gui_images_release_previous(gui, image);
            image->status = GUI_IMAGE_ERROR;
            m_string_move(image->error, load->error);
            m_string_init(load->error);
        }
    }
    gui_images_load_free(load);
    gui_images_start_queued(gui);
}

static void gui_images_start_queued(gui_t* gui) {
    struct gui_images_t* images = gui->images;
    const size_t max = (size_t)MAX(gui->app->settings->image_decode_threads, 1);
    while(images->decoding < max && !gui_image_ptr_array_empty_p(images->queued)) {
        gui_image_t* image;
        gui_image_ptr_array_pop_at(&image, images->queued, 0);
        plat_path_t* path = image->preview > 0 ?
                                app_game_preview_path(gui->app, image->id, image->preview - 1) :
                                app_game_cover_path(gui->app, image->id);
        if(path == NULL) {
            gui_images_release_previous(gui, image);
            image->status = GUI_IMAGE_MISSING;
            continue;
        }
        const tex_compress_t format = gui->app->settings->tex_compress;
        gui_image_load_t* load = malloc(sizeof(gui_image_load_t));
        load->gui = gui;
        load->image = image;
        load->path = path;
        load->cache = format != TEX_COMPRESS_DISABLED && image->preview == 0 ?
                          app_game_cache_path(gui->app, image->id, format) :
                          NULL;
        load->gpu = images->gpu;
        load->from_cache = false;
        load->animated = gui->app->settings->play_gifs;
        load->frames = (images_frames_t){};
        m_string_init(load->error);
        load->ok = false;
        image->load = load;
        images->decoding++;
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
        gui_images_dequeue(gui, image);
        gui_image_ptr_array_push_back(gui->images->queued, image);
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

static SDL_GPUTexture* gui_images_upload_frame(
    gui_t* gui,
    SDL_GPUCopyPass* copy_pass,
    const images_frames_t* frames,
    size_t index) {
    if(gui->window_gpu == NULL) {
        return (SDL_GPUTexture*)(uintptr_t)1;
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
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(
        gui->window_gpu,
        &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
            .size = (uint32_t)frames->frame_size,
        });
    uint8_t* mapped = SDL_MapGPUTransferBuffer(gui->window_gpu, transfer, false);
    memcpy(mapped, frames->frames[index], frames->frame_size);
    SDL_UnmapGPUTransferBuffer(gui->window_gpu, transfer);
    SDL_UploadToGPUTexture(
        copy_pass,
        &(SDL_GPUTextureTransferInfo){.transfer_buffer = transfer},
        &(SDL_GPUTextureRegion){
            .texture = texture,
            .w = frames->width,
            .h = frames->height,
            .d = 1,
        },
        false);
    // Released once the upload is done
    SDL_ReleaseGPUTransferBuffer(gui->window_gpu, transfer);
    return texture;
}

static void gui_images_upload(gui_t* gui) {
    SDL_GPUCommandBuffer* command_buffer = NULL;
    SDL_GPUCopyPass* copy_pass = NULL;
    const plat_time_ms_t stop = plat_time_get_mono_ms() + GUI_IMAGES_UPLOAD_BUDGET_MS;
    bool first = true;
    for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
        gui_image_t* image = pair->value;
        if(!image->decoded || image->uploaded == image->frames.count) continue;
        if(gui->window_gpu != NULL && copy_pass == NULL) {
            command_buffer = SDL_AcquireGPUCommandBuffer(gui->window_gpu);
            copy_pass = SDL_BeginGPUCopyPass(command_buffer);
        }
        while(image->uploaded < image->frames.count && (first || plat_time_get_mono_ms() < stop)) {
            first = false;
            SDL_GPUTexture* texture = gui_images_upload_frame(
                gui,
                copy_pass,
                &image->frames,
                image->uploaded);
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
            }
        }
        if(image->uploaded == image->frames.count) {
            gui_images_release_previous(gui, image);
            for(size_t i = 0; i < image->frames.count; i++) {
                free(image->frames.frames[i]);
                image->frames.frames[i] = NULL;
            }
        }
        if(plat_time_get_mono_ms() >= stop) break;
    }
    if(copy_pass != NULL) {
        SDL_EndGPUCopyPass(copy_pass);
        SDL_SubmitGPUCommandBuffer(command_buffer);
    }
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
    gui_images_upload(gui);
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
