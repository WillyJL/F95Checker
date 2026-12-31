#pragma once

#include <json-c/json.h>
#include <plat/plat.h>

#include "types/datetime.h"

#define RPDL_HOST "https://dl.rpdl.net"

// Python's raise_rpdl_error(), the maintenance page
bool rpdl_is_downtime(const void* data, size_t size);

// Python's query for a game: & becomes And, then only ASCII letters and digits
void rpdl_search_query(const char* name, m_string_ptr out);

M_TUPLE_DEF2(
    rpdl_torrent,
    (id, int64_t),
    (title, m_string_t),
    (size, int64_t),
    (seeders, m_string_t),
    (leechers, m_string_t),
    (date, timestamp_t))
#define M_OPL_rpdl_torrent_t() \
    M_TUPLE_OPLIST(            \
        rpdl_torrent,          \
        M_INT_OPLIST(int64_t), \
        M_OPL_m_string_t(),    \
        M_INT_OPLIST(int64_t), \
        M_OPL_m_string_t(),    \
        M_OPL_m_string_t(),    \
        M_OPL_timestamp_t())
M_ARRAY_DEF(rpdl_torrent_array, rpdl_torrent_t)
#define M_OPL_rpdl_torrent_array_t() M_ARRAY_OPLIST(rpdl_torrent_array, M_OPL_rpdl_torrent_t())

// Python's torrent_search() results, false if the response isn't one
bool rpdl_search_results(json_object* json, rpdl_torrent_array_ptr out);

// Of a successful login, false if the response isn't one
bool rpdl_login_result(json_object* json, m_string_ptr username, m_string_ptr token);
// Error message of a failed login or registration, empty if there is none
void rpdl_error_message(json_object* json, m_string_ptr out);

typedef enum : uint8_t {
    RPDL_CHECK_OK,
    // The token is invalid or expired, or the tracker has none of it
    RPDL_CHECK_UNAUTHENTICATED,
    // JSON that isn't a token error
    RPDL_CHECK_UNKNOWN,
    // Not a torrent file
    RPDL_CHECK_INVALID,
} rpdl_check_t;

// Python's has_authenticated_tracker() for a downloaded torrent file
rpdl_check_t rpdl_torrent_check(const void* data, size_t size);
// Name in its info, false if it isn't a torrent file or has none
bool rpdl_torrent_name(const void* data, size_t size, m_string_ptr out);
