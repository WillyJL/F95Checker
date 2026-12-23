#pragma once

#include "app.h"

// Applies connection settings to new requests
void app_net_configure(app_t* app);

void app_refresh_init(app_t* app);
// After the requests are done
void app_refresh_free(app_t* app);

void app_images_init(app_t* app);
// After the jobs are done
void app_images_free(app_t* app);
// Renames are quick, so it's done right away to keep the files in step with the game
void app_images_game_move(app_t* app, game_id_t old_id, game_id_t new_id);
// With its previews, on a worker
void app_images_game_delete(app_t* app, game_id_t id);
// Its cover is known now even if the scan saw it differently, and gets reloaded
void app_images_touch(app_t* app, game_id_t id);
// Starts compressing the next queued cover unless one is being compressed
void app_images_compress_next(app_t* app);
