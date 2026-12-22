#include "images.h"

#include "images/decode.h"

#define PFX "Gui"

// Spent uploading textures each frame, at least one is uploaded
#define GUI_IMAGES_UPLOAD_BUDGET_MS 4

typedef struct gui_image_load_t gui_image_load_t;

typedef struct {
    game_id_t id;
    uint32_t version;
    gui_image_status_t status;
    m_string_t error;
    // Decoded, waiting for upload
    images_frames_t frames;
    bool decoded;
    SDL_GPUTexture** textures;
    size_t uploaded;
    size_t frame;
    float32_t elapsed;
    int32_t animated_frame_count;
    bool used;
    gui_image_load_t* load;
} gui_image_t;

M_DICT_DEF2(gui_image_dict, game_id_t, M_OPL_game_id_t(), gui_image_t*, M_PTR_OPLIST)
#define M_OPL_gui_image_dict_t() M_DICT_OPLIST(gui_image_dict, M_OPL_game_id_t(), M_PTR_OPLIST)

M_ARRAY_DEF(gui_image_ptr_array, gui_image_t*, M_PTR_OPLIST)
#define M_OPL_gui_image_ptr_array_t() M_ARRAY_OPLIST(gui_image_ptr_array, M_PTR_OPLIST)

struct gui_images_t {
    gui_image_dict_t images;
    // Waiting for a free decode slot, in order of use
    gui_image_ptr_array_t queued;
    size_t decoding;
};

// Outlives the image if it's unloaded meanwhile
struct gui_image_load_t {
    gui_t* gui;
    gui_image_t* image;
    job_t* job;
    plat_path_t* path;
    bool animated;
    images_frames_t frames;
    m_string_t error;
    bool ok;
};

void gui_images_init(gui_t* gui) {
    gui->images = malloc(sizeof(struct gui_images_t));
    gui_image_dict_init(gui->images->images);
    gui_image_ptr_array_init(gui->images->queued);
    gui->images->decoding = 0;
}

// Headless in tests, where any non NULL texture will do
static void gui_images_release_textures(gui_t* gui, gui_image_t* image) {
    for(size_t i = 0; i < image->uploaded; i++) {
        if(gui->window_gpu != NULL) {
            SDL_ReleaseGPUTexture(gui->window_gpu, image->textures[i]);
        }
    }
    free(image->textures);
    image->textures = NULL;
    image->uploaded = 0;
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

static void gui_images_load_work(job_t* job, void* ctx) {
    UNUSED(job);
    gui_image_load_t* load = ctx;
    load->ok = images_decode(
        plat_path_cstr(load->path),
        load->animated,
        &load->frames,
        load->error);
}

static void gui_images_start_queued(gui_t* gui);

static void gui_images_load_free(gui_image_load_t* load) {
    if(load->ok) {
        images_frames_free(&load->frames);
    }
    m_string_clear(load->error);
    plat_path_free(load->path);
    free(load);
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
        } else {
            PLAT_LOG_W(PFX, "Cover of game %d: %s", image->id, m_string_get_cstr(load->error));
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
        plat_path_t* path = app_game_cover_path(gui->app, image->id);
        if(path == NULL) {
            image->status = GUI_IMAGE_MISSING;
            continue;
        }
        gui_image_load_t* load = malloc(sizeof(gui_image_load_t));
        load->gui = gui;
        load->image = image;
        load->path = path;
        load->animated = gui->app->settings->play_gifs;
        load->frames = (images_frames_t){};
        m_string_init(load->error);
        load->ok = false;
        image->load = load;
        images->decoding++;
        load->job = jobs_submit(gui->app->jobs, gui_images_load_work, gui_images_load_done, load);
    }
}

static gui_image_t* gui_images_get(gui_t* gui, game_id_t id) {
    gui_image_t** found = gui_image_dict_get(gui->images->images, id);
    if(found != NULL) return *found;
    gui_image_t* image = malloc(sizeof(gui_image_t));
    *image = (gui_image_t){.id = id, .status = GUI_IMAGE_LOADING};
    m_string_init(image->error);
    image->version = app_game_cover_version(gui->app, id) - 1;
    gui_image_dict_set_at(gui->images->images, id, image);
    return image;
}

static bool gui_images_is_loaded(const gui_image_t* image) {
    return image->load != NULL || image->decoded;
}

gui_image_status_t gui_images_use(gui_t* gui, game_id_t id, const char** error) {
    // Until the covers are found, it's not known if it's missing
    if(!gui->app->images_loaded) return GUI_IMAGE_LOADING;
    gui_image_t* image = gui_images_get(gui, id);
    image->used = true;
    const uint32_t version = app_game_cover_version(gui->app, id);
    if(image->version != version) {
        gui_images_unload(gui, image);
        image->version = version;
        image->status = GUI_IMAGE_LOADING;
    }
    if(image->status == GUI_IMAGE_LOADING && !gui_images_is_loaded(image)) {
        gui_images_dequeue(gui, image);
        gui_image_ptr_array_push_back(gui->images->queued, image);
        gui_images_start_queued(gui);
    }
    if(error != NULL) {
        *error = m_string_get_cstr(image->error);
    }
    return image->status;
}

SDL_GPUTexture* gui_images_texture(gui_t* gui, game_id_t id, ImVec2* size) {
    gui_image_t** found = gui_image_dict_get(gui->images->images, id);
    if(found == NULL || (*found)->status != GUI_IMAGE_READY) return NULL;
    gui_image_t* image = *found;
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

static SDL_GPUTexture* gui_images_upload_frame(
    gui_t* gui,
    SDL_GPUCopyPass* copy_pass,
    const SDL_Surface* frame) {
    if(gui->window_gpu == NULL) {
        return (SDL_GPUTexture*)(uintptr_t)1;
    }
    SDL_GPUTexture* texture = SDL_CreateGPUTexture(
        gui->window_gpu,
        &(SDL_GPUTextureCreateInfo){
            .type = SDL_GPU_TEXTURETYPE_2D,
            .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
            .width = (uint32_t)frame->w,
            .height = (uint32_t)frame->h,
            .layer_count_or_depth = 1,
            .num_levels = 1,
        });
    if(texture == NULL) {
        gui_perror("SDL_CreateGPUTexture()");
        return NULL;
    }
    const uint32_t row = (uint32_t)frame->w * 4;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(
        gui->window_gpu,
        &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
            .size = row * (uint32_t)frame->h,
        });
    uint8_t* mapped = SDL_MapGPUTransferBuffer(gui->window_gpu, transfer, false);
    for(int32_t y = 0; y < frame->h; y++) {
        memcpy(
            mapped + (size_t)y * row,
            (const uint8_t*)frame->pixels + (size_t)y * (size_t)frame->pitch,
            row);
    }
    SDL_UnmapGPUTransferBuffer(gui->window_gpu, transfer);
    SDL_UploadToGPUTexture(
        copy_pass,
        &(SDL_GPUTextureTransferInfo){.transfer_buffer = transfer},
        &(SDL_GPUTextureRegion){
            .texture = texture,
            .w = (uint32_t)frame->w,
            .h = (uint32_t)frame->h,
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
                image->frames.frames[image->uploaded]);
            if(texture == NULL) {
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
            // Only the durations are still needed
            for(size_t i = 0; i < image->frames.count; i++) {
                SDL_DestroySurface(image->frames.frames[i]);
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

void gui_images_tick(gui_t* gui) {
    if(gui->app->settings->unload_offscreen_images) {
        for each(const gui_image_dict_itref_t*, pair, gui_image_dict_t, gui->images->images) {
            gui_image_t* image = pair->value;
            if(!image->used && (gui_images_is_loaded(image) || image->status == GUI_IMAGE_READY)) {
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
