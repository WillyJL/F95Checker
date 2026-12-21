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
