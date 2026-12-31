#pragma once

#include <plat/plat.h>

#include "types/msgbox.h"

typedef enum : uint8_t {
    F95INDEXER_RESULT_OK,
    F95INDEXER_RESULT_DOWNTIME,
    _F95INDEXER_RESULT_MAX,
} f95indexer_result_t;

// Recognizes error pages from the proxy in front of the F95Checker Cache API.
// Errors from the API itself are JSON and specific to each endpoint.
f95indexer_result_t f95indexer_classify(const m_bstring_t body);

// Message for the user about a result that is not OK
msgbox_t* f95indexer_result_msgbox(f95indexer_result_t result);

#include "game/game.h"
#include "types/datetime.h"

#define F95INDEXER_FAST_CHECK_MAX_IDS         (10)
#define F95INDEXER_INDEX_ERROR_THREAD_MISSING ("THREAD_MISSING")

// The F95Checker Cache API, F95INDEXER_URL overrides it like Python
const char* f95indexer_host(void);
void f95indexer_fast_check_url(const game_id_t* ids, size_t count, m_string_ptr out);
void f95indexer_full_check_url(game_id_t id, timestamp_t last_changed, m_string_ptr out);

M_DICT_DEF2(f95indexer_last_changes, int32_t, M_BASIC_OPLIST, timestamp_t, M_BASIC_OPLIST)
#define M_OPL_f95indexer_last_changes_t() \
    M_DICT_OPLIST(f95indexer_last_changes, M_BASIC_OPLIST, M_BASIC_OPLIST)

// Thread ids to when they last changed, from a fast check. False if it's not a JSON object.
bool f95indexer_parse_fast_check(const m_bstring_t body, f95indexer_last_changes_t out);

typedef struct {
    // There can be an index error with or without thread data
    bool has_data;
    m_string_t name;
    m_string_t version;
    m_string_t developer;
    game_type_t type;
    game_status_t status;
    datestamp_t last_updated;
    float32_t score;
    uint32_t votes;
    m_bitset_t tags;
    m_string_list_t unknown_tags;
    m_string_t image_url;
    m_string_list_t previews_urls;
    game_download_list_t downloads;
    uint32_t reviews_total;
    game_review_list_t reviews;
    m_string_t description;
    m_string_t changelog;
    // Empty if none
    m_string_t index_error;
} f95indexer_thread_t;

void f95indexer_thread_init(f95indexer_thread_t* thread);
void f95indexer_thread_clear(f95indexer_thread_t* thread);

// From a full check. The API gives every value as a string, some of them JSON. Unknown types,
// statuses and tags fall back like Python. False if something is missing or malformed.
bool f95indexer_parse_full_check(const m_bstring_t body, f95indexer_thread_t* out);
