#pragma once

#include <json-c/json.h>
#include <plat/plat.h>

#include "types/msgbox.h"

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

// Message for the user about a result that is not OK, for the same response that was classified.
// Python doesn't show it for a captcha, since the user was already asked to solve it.
msgbox_t* f95zone_result_msgbox(f95zone_result_t result, const m_bstring_t body);
msgbox_t* f95zone_result_json_msgbox(f95zone_result_t result, json_object* json);
