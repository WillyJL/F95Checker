#include "f95indexer.h"

static const char f95indexer_downtime_marker[] = "<div id=\"cf-error-details\" class=\"p-0\">";

f95indexer_result_t f95indexer_classify(const m_bstring_t body) {
    if(m_bstring_empty_p(body) || m_bstring_search_cstr(
                                      body,
                                      f95indexer_downtime_marker,
                                      strlen(f95indexer_downtime_marker),
                                      0) != M_BSTRING_FAILURE) {
        return F95INDEXER_RESULT_DOWNTIME;
    }
    return F95INDEXER_RESULT_OK;
}

msgbox_t* f95indexer_result_msgbox(f95indexer_result_t result) {
    plat_assert(result == F95INDEXER_RESULT_DOWNTIME);
    return msgbox_init(
        MSGBOX_LEVEL_WARN,
        "Server downtime",
        "The F95Checker Cache API is currently unreachable,\n"
        "please retry in a few minutes.");
}
