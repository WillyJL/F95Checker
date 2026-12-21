#define TEST_SUITE "f95indexer"
#include "test.h"

#include "f95indexer/f95indexer.h"

static f95indexer_result_t classify(const char* data) {
    m_bstring_t body;
    m_bstring_init(body);
    m_bstring_push_back_bytes(body, strlen(data), data);
    f95indexer_result_t result = f95indexer_classify(body);
    m_bstring_clear(body);
    return result;
}

TEST(classify) {
    CHECK_INT(classify(""), F95INDEXER_RESULT_DOWNTIME);
    CHECK_INT(
        classify("<body><div id=\"cf-error-details\" class=\"p-0\"></div></body>"),
        F95INDEXER_RESULT_DOWNTIME);
    CHECK_INT(classify("{\"1\":1700000000}"), F95INDEXER_RESULT_OK);
    CHECK_INT(classify("<title>Error 429</title>"), F95INDEXER_RESULT_OK);
}

TEST(downtime_msgbox) {
    msgbox_t* msgbox = f95indexer_result_msgbox(F95INDEXER_RESULT_DOWNTIME);
    CHECK_INT(msgbox->level, MSGBOX_LEVEL_WARN);
    CHECK_MSTR(msgbox->title, "Server downtime");
    msgbox_free(msgbox);
}
