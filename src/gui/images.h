#pragma once

#include "gui.h"
#include "images/decode.h"

// Covers and previews loaded on demand: decoded on a worker, uploaded to the GPU a few at a time on the main
// thread, and unloaded when offscreen if the setting is on, like Python's imagehelper

typedef enum : uint8_t {
    // Or not known yet
    GUI_IMAGE_LOADING,
    GUI_IMAGE_READY,
    GUI_IMAGE_MISSING,
    GUI_IMAGE_ERROR,
} gui_image_status_t;

void gui_images_init(gui_t* gui);
void gui_images_free(gui_t* gui);

// Keeps it loaded this frame and starts loading it if needed. The error is set for
// GUI_IMAGE_ERROR and valid until the next frame.
gui_image_status_t gui_images_use(gui_t* gui, game_id_t id, const char** error);

// Texture of the current frame and its size, NULL unless ready. Animates once per frame. With
// loaded, a big first frame is also returned while it's uploaded, and only the top part of its
// height in loaded is filled, 1 once it's all there.
SDL_GPUTexture* gui_images_texture(gui_t* gui, game_id_t id, ImVec2* size, float32_t* loaded);
// Same for the previews of the game while they're loaded, only use the downloaded ones
gui_image_status_t gui_images_use_preview(
    gui_t* gui,
    game_id_t id,
    size_t index,
    const char** error);
SDL_GPUTexture* gui_images_texture_preview(
    gui_t* gui,
    game_id_t id,
    size_t index,
    ImVec2* size,
    float32_t* loaded);

// The app's square logo, uploaded when first used. NULL if that failed.
SDL_GPUTexture* gui_images_logo(gui_t* gui);

// After drawing a frame: unloads the ones not used, then uploads decoded ones within a time budget
void gui_images_tick(gui_t* gui);
// While hidden, nothing is drawn
void gui_images_unload_all(gui_t* gui);
// Compressed formats the GPU supports, none without one
images_gpu_formats_t gui_images_gpu_formats(gui_t* gui);
// After settings that change how they're loaded, keeping them shown until reloaded
void gui_images_reload_all(gui_t* gui);
