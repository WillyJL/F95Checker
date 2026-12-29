#pragma once

#include "images.h"

// Internals for tests

typedef struct {
    uint64_t budget_ns;
    uint32_t band_size;
} gui_images_pace_t;

// How long to upload for each frame and the size of the bands of big frames
gui_images_pace_t gui_images_upload_pace(float32_t refresh_rate);

// Counts as that many animated images decoding, which take GIF slots
void gui_images_gifs_hold(gui_t* gui, size_t count);
// Seconds the cover waited for its next frame while playing
float32_t gui_images_stalled(gui_t* gui, game_id_t id);
// Instead of the ones the GPU supports, set on init
void gui_images_gpu_formats_set(gui_t* gui, images_gpu_formats_t formats);
// Of the staging buffer, 0 when it's released
uint32_t gui_images_staging_size(gui_t* gui);
// Frames of the image on the GPU so far
size_t gui_images_uploaded(gui_t* gui, game_id_t id);
