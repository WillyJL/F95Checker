#pragma once

#include <json-c/json.h>
#include <plat/plat.h>

#include "types/msgbox.h"

#define F95ZONE_DOMAIN "f95zone.to"

typedef enum : uint8_t {
    F95ZONE_RESULT_OK,
    // Error page of the forum, with a message
    F95ZONE_RESULT_FORUM_ERROR,
    F95ZONE_RESULT_RATE_LIMIT,
    F95ZONE_RESULT_CAPTCHA,
    F95ZONE_RESULT_DOWNTIME,
    F95ZONE_RESULT_LOGIN_EXPIRED,
    // Error status in a JSON response
    F95ZONE_RESULT_API_ERROR,
    _F95ZONE_RESULT_MAX,
} f95zone_result_t;

// Recognizes error pages by their content, F95zone doesn't always use the right status codes.
// For JSON endpoints use this first, then f95zone_classify_json() after parsing.
f95zone_result_t f95zone_classify(const m_bstring_t body);
f95zone_result_t f95zone_classify_json(json_object* json);

// Like Python's request(), which retries rate limit pages and asks to solve captchas before the
// caller classifies the response
bool f95zone_is_rate_limit(const m_bstring_t body);
bool f95zone_is_captcha(const m_bstring_t body);
// Of the latest updates page Python uses to check the login quickly
bool f95zone_is_logged_in(const m_bstring_t body);

// Message for the user about a result that is not OK, for the same response that was classified.
// Python doesn't show it for a captcha, since the user was already asked to solve it.
msgbox_t* f95zone_result_msgbox(f95zone_result_t result, const m_bstring_t body);
msgbox_t* f95zone_result_json_msgbox(f95zone_result_t result, json_object* json);

M_TUPLE_DEF2(f95zone_thread_match, (title, m_string_t), (id, int32_t))
#define M_OPL_f95zone_thread_match_t() \
    M_TUPLE_OPLIST(f95zone_thread_match, M_OPL_m_string_t(), M_INT_OPLIST(int32_t))

M_ARRAY_DEF(f95zone_thread_match_array, f95zone_thread_match_t)
#define M_OPL_f95zone_thread_match_array_t() \
    M_ARRAY_OPLIST(f95zone_thread_match_array, M_OPL_f95zone_thread_match_t())

// Thread links in text, like threads/title.123/ or threads/123/, the title is empty without one
void f95zone_extract_thread_matches(const char* text, f95zone_thread_match_array_ptr out);

// Threads linked by an exported bookmarks HTML file, like Python looks at every href
void f95zone_extract_bookmarks(const void* data, size_t size, f95zone_thread_match_array_ptr out);
// Thread of an .url Internet Shortcut file, read like Python's configparser does
void f95zone_extract_url_shortcut(const char* text, f95zone_thread_match_array_ptr out);

typedef enum : uint8_t {
    F95ZONE_NOTIFS_OK,
    // Not logged in, Python logs in and tries again
    F95ZONE_NOTIFS_NO_VISITOR,
    F95ZONE_NOTIFS_INVALID,
} f95zone_notifs_t;

// Unread alerts and direct messages of the notifications popup endpoint, like Python's
// check_notifs() which reads them from strings with thousands separators
f95zone_notifs_t f95zone_notifs_parse(json_object* json, int64_t* alerts, int64_t* inbox);
// Python's text about them, empty when there are none
void f95zone_notifs_message(int64_t alerts, int64_t inbox, m_string_ptr out);

typedef enum : uint8_t {
    // The new tab of watched threads or bookmarks
    F95ZONE_LIST_NEW,
    // The games and other tabs of watched threads
    F95ZONE_LIST_WATCHED,
    F95ZONE_LIST_BOOKMARKS,
} f95zone_list_t;

// Threads on a page of the watched threads or bookmarks, like Python's imports. False when the
// page has none, after the last one.
bool f95zone_list_threads(
    const void* data,
    size_t size,
    f95zone_list_t list,
    f95zone_thread_match_array_ptr out);

// Python's latest_updates_search_sanitize_query(), Latest Updates struggles with some words and
// symbols and only uses the first 30 characters
void f95zone_search_sanitize(const char* query, m_string_ptr out);

M_TUPLE_DEF2(f95zone_search_result, (title, m_string_t), (creator, m_string_t), (id, int32_t))
#define M_OPL_f95zone_search_result_t() \
    M_TUPLE_OPLIST(                     \
        f95zone_search_result,          \
        M_OPL_m_string_t(),             \
        M_OPL_m_string_t(),             \
        M_INT_OPLIST(int32_t))

M_ARRAY_DEF(f95zone_search_result_array, f95zone_search_result_t)
#define M_OPL_f95zone_search_result_array_t() \
    M_ARRAY_OPLIST(f95zone_search_result_array, M_OPL_f95zone_search_result_t())

// Latest Updates wants a login to search, then Python logs in and searches again
bool f95zone_search_needs_login(json_object* json);
// Results of a Latest Updates search, false if the response isn't one
bool f95zone_search_results(json_object* json, f95zone_search_result_array_ptr out);

// Host of an http(s) url, empty if it isn't one
void f95zone_url_domain(const char* url, m_string_ptr out);
// On any F95zone domain or subdomain, with a path, like Python
bool f95zone_is_url(const char* url);
