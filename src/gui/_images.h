#pragma once

#include "images.h"

// Internals for tests

// Taken by animated images while they decode
plat_semaphore_t* gui_images_gif_slots(gui_t* gui);
// Frames of the image on the GPU so far
size_t gui_images_uploaded(gui_t* gui, game_id_t id);
