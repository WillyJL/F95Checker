#pragma once

#include <plat/plat.h>

#include "game.h"

#include "f95indexer/f95indexer.h"

// Like Python's last_check_before(), whether checked is an older app version than before. Empty
// is version 0.
bool game_last_check_before(const char* before, const char* checked);

// Whether a refresh of the whole library leaves the game out, like Python. Custom games always are.
bool game_refresh_skips(
    const game_t* game,
    bool refresh_archived,
    bool refresh_completed,
    bool image_missing);

// After a fast check, whether the game needs a full check, like Python
bool game_needs_full_check(
    const game_t* game,
    timestamp_t last_changed,
    bool full,
    const char* app_version,
    bool image_missing);

typedef struct {
    // Changed in a way that goes in the updates popup, with what it was before
    bool updated;
    m_string_t old_name;
    m_string_t old_version;
    game_status_t old_status;
    // The image url changed or the image is missing
    bool fetch_image;
    // To add in this order, without timestamps
    game_timeline_event_list_t events;
} game_check_result_t;

void game_check_result_init(game_check_result_t* result);
void game_check_result_clear(game_check_result_t* result);

// Applies the data of a full check to the game, like Python. The thread must have data.
void game_apply_thread(
    game_t* game,
    const f95indexer_thread_t* thread,
    timestamp_t last_changed,
    const char* app_version,
    bool image_missing,
    game_check_result_t* result);

// Python's str() of a float, shortest that reads back the same, always with a decimal point
void game_check_float_format(float32_t value, m_string_ptr out);
