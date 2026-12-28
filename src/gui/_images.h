#pragma once

#include "images.h"

// Internals for tests

// Counts as that many animated images decoding, which take GIF slots
void gui_images_gifs_hold(gui_t* gui, size_t count);
// Seconds the cover waited for its next frame while playing
float32_t gui_images_stalled(gui_t* gui, game_id_t id);
// Frames of the image on the GPU so far
size_t gui_images_uploaded(gui_t* gui, game_id_t id);
