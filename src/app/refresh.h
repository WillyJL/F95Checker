#pragma once

#include <plat/plat.h>

#include "game/game.h"
#include "net/net.h"

// What a game was before a refresh changed it, for the updates popup
M_TUPLE_DEF2(app_update, (name, m_string_t), (version, m_string_t), (status, game_status_t))
#define M_OPL_app_update_t() \
    M_TUPLE_OPLIST(app_update, M_OPL_m_string_t(), M_OPL_m_string_t(), M_BASIC_OPLIST)

M_DICT_DEF2(app_updates, game_id_t, M_OPL_game_id_t(), app_update_t, M_OPL_app_update_t())
#define M_OPL_app_updates_t() M_DICT_OPLIST(app_updates, M_OPL_game_id_t(), M_OPL_app_update_t())

// Games for each error the API gave
M_DICT_DEF2(app_api_errors, m_string_t, M_STRING_OPLIST, game_id_set_t, M_OPL_game_id_set_t())
#define M_OPL_app_api_errors_t() \
    M_DICT_OPLIST(app_api_errors, M_STRING_OPLIST, M_OPL_game_id_set_t())

M_ARRAY_DEF(net_request_ptr_array, net_request_t*, M_PTR_OPLIST)
#define M_OPL_net_request_ptr_array_t() M_ARRAY_OPLIST(net_request_ptr_array, M_PTR_OPLIST)

struct app_image_download_t;
M_ARRAY_DEF(app_image_download_ptr_array, struct app_image_download_t*, M_PTR_OPLIST)
#define M_OPL_app_image_download_ptr_array_t() \
    M_ARRAY_OPLIST(app_image_download_ptr_array, M_PTR_OPLIST)

typedef struct {
    bool active;
    // Games and the notifications check, done and to do, for the progress bar
    size_t progress;
    size_t total;
    // Refreshing the whole library rather than some games
    bool library;
    bool full;
    // Stops at the first error, like Python
    bool failed;
    // Checking notifications after the games like Python, or on their own
    bool notifs;
    bool notifs_running;
    net_request_ptr_array_t requests;
    // Covers of the games full checked
    app_image_download_ptr_array_t downloads;
    net_limit_t* fast_limit;
    net_limit_t* full_limit;
    // In flight, for the status text
    size_t full_checks;
    size_t fast_check_items;
    app_updates_t pending_updates;
    app_api_errors_t pending_api_errors;
    game_id_set_t pending_missing_threads;

    // Results for the gui. Updates are merged with earlier refreshes until the gui clears them,
    // errors and missing threads are only from the last refresh, like Python.
    app_updates_t updates;
    app_api_errors_t api_errors;
    game_id_set_t missing_threads;
    // Bumped when a refresh finishes, with or without results
    uint32_t results_generation;
    // Also bumped when a refresh that failed or was cancelled still found updates
    uint32_t updates_generation;
    // Unread counts of the last notifications check, its generation is bumped when one succeeds
    int64_t notifs_alerts;
    int64_t notifs_inbox;
    uint32_t notifs_generation;
} app_refresh_t;
