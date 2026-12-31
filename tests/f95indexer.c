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

static void body_set(m_bstring_t body, const char* data) {
    m_bstring_reset(body);
    m_bstring_push_back_bytes(body, strlen(data), data);
}

TEST(parse_fast_check) {
    m_bstring_t body;
    m_bstring_init(body);
    f95indexer_last_changes_t changes;
    f95indexer_last_changes_init(changes);

    body_set(body, "{\"1\": 1700000000, \"42\": 1700000001, \"bad\": 5}");
    const bool ok = f95indexer_parse_fast_check(body, changes);
    const size_t count = f95indexer_last_changes_size(changes);
    const timestamp_t* first = f95indexer_last_changes_get(changes, 1);
    const timestamp_t* second = f95indexer_last_changes_get(changes, 42);
    const bool first_ok = first != NULL && *first == 1700000000;
    const bool second_ok = second != NULL && *second == 1700000001;
    body_set(body, "[1, 2]");
    const bool array = f95indexer_parse_fast_check(body, changes);
    body_set(body, "{\"1\": ");
    const bool truncated = f95indexer_parse_fast_check(body, changes);

    f95indexer_last_changes_clear(changes);
    m_bstring_clear(body);
    CHECK(ok);
    CHECK_INT(count, 2);
    CHECK(first_ok);
    CHECK(second_ok);
    CHECK(!array);
    CHECK(!truncated);
}

static const char full_check_body
    [] = "{"
         "\"name\": \"Some Game\","
         "\"version\": \"0.5\","
         "\"developer\": \"Dev\","
         "\"type\": \"14\","
         "\"status\": \"3\","
         "\"last_updated\": \"1700000000\","
         "\"score\": \"4.5\","
         "\"votes\": \"12\","
         "\"tags\": \"[1, 4, 9999]\","
         "\"unknown_tags\": \"[\\\"new tag\\\"]\","
         "\"image_url\": \"https://attachments.f95zone.to/image.png\","
         "\"previews_urls\": \"[\\\"https://a/1.png\\\", \\\"https://a/2.png\\\"]\","
         "\"downloads\": \"[[\\\"Win\\\", [[\\\"Mega\\\", \\\"https://mega.nz/x\\\"]]]]\","
         "\"reviews_total\": \"3\","
         "\"reviews\": \"[{\\\"user\\\": \\\"u\\\", \\\"score\\\": 4.0, \\\"message\\\": \\\"m\\\", "
         "\\\"likes\\\": 2, \\\"timestamp\\\": 1700000000, \\\"extra\\\": 1}]\","
         "\"description\": \"Desc\","
         "\"changelog\": \"Log\""
         "}";

TEST(parse_full_check) {
    m_bstring_t body;
    m_bstring_init(body);
    f95indexer_thread_t thread;
    f95indexer_thread_init(&thread);

    body_set(body, full_check_body);
    const bool ok = f95indexer_parse_full_check(body, &thread);
    const bool has_data = thread.has_data;
    const bool no_error = m_string_empty_p(thread.index_error);
    const bool name = m_string_equal_cstr_p(thread.name, "Some Game");
    const game_type_t type = thread.type;
    const game_status_t status = thread.status;
    const datestamp_t last_updated = thread.last_updated;
    const float32_t score = thread.score;
    const uint32_t votes = thread.votes;
    const bool tags = m_bitset_get(thread.tags, 1) && m_bitset_get(thread.tags, 4) &&
                      m_bitset_get(thread.tags, GAME_TAG_UNKNOWN) &&
                      m_bitset_popcount(thread.tags) == 3;
    const size_t unknown_tags = m_string_list_size(thread.unknown_tags);
    const size_t previews = m_string_list_size(thread.previews_urls);
    const size_t downloads = game_download_list_size(thread.downloads);
    const uint32_t reviews_total = thread.reviews_total;
    const size_t reviews = game_review_list_size(thread.reviews);

    f95indexer_thread_clear(&thread);
    m_bstring_clear(body);
    CHECK(ok);
    CHECK(has_data);
    CHECK(no_error);
    CHECK(name);
    CHECK_INT(type, GAME_TYPE_RENPY);
    CHECK_INT(status, GAME_STATUS_ON_HOLD);
    CHECK_INT(last_updated, 1700000000);
    CHECK_FLOAT(score, 4.5f);
    CHECK_INT(votes, 12);
    CHECK(tags);
    CHECK_INT(unknown_tags, 1);
    CHECK_INT(previews, 2);
    CHECK_INT(downloads, 1);
    CHECK_INT(reviews_total, 3);
    CHECK_INT(reviews, 1);
}

TEST(parse_full_check_errors) {
    m_bstring_t body;
    m_bstring_init(body);
    f95indexer_thread_t thread;
    f95indexer_thread_init(&thread);

    // Only an index error, no thread data
    body_set(body, "{\"INDEX_ERROR\": \"THREAD_MISSING\"}");
    const bool missing_ok = f95indexer_parse_full_check(body, &thread);
    const bool missing = !thread.has_data && m_string_equal_cstr_p(
                                                 thread.index_error,
                                                 F95INDEXER_INDEX_ERROR_THREAD_MISSING);

    // Unknown types and statuses fall back, like Python
    f95indexer_thread_clear(&thread);
    f95indexer_thread_init(&thread);
    m_string_t data;
    m_string_init_set(data, full_check_body);
    m_string_replace_cstr(data, "\"type\": \"14\"", "\"type\": \"abc\"");
    m_string_replace_cstr(data, "\"status\": \"3\"", "\"status\": \"99\"");
    body_set(body, m_string_get_cstr(data));
    const bool unknown_ok = f95indexer_parse_full_check(body, &thread);
    const bool unknown = thread.type == GAME_TYPE_UNKNOWN && thread.status == GAME_STATUS_UNKNOWN;

    // Bad numbers are errors
    m_string_set_cstr(data, full_check_body);
    m_string_replace_cstr(data, "\"votes\": \"12\"", "\"votes\": \"many\"");
    body_set(body, m_string_get_cstr(data));
    const bool bad_votes = f95indexer_parse_full_check(body, &thread);
    m_string_set_cstr(data, full_check_body);
    m_string_replace_cstr(data, "\"developer\": \"Dev\",", "");
    body_set(body, m_string_get_cstr(data));
    const bool no_developer = f95indexer_parse_full_check(body, &thread);
    body_set(body, "not json");
    const bool not_json = f95indexer_parse_full_check(body, &thread);

    m_string_clear(data);
    f95indexer_thread_clear(&thread);
    m_bstring_clear(body);
    CHECK(missing_ok);
    CHECK(missing);
    CHECK(unknown_ok);
    CHECK(unknown);
    CHECK(!bad_votes);
    CHECK(!no_developer);
    CHECK(!not_json);
}
