#pragma once

#include "images.h"

// Internals for tests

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
