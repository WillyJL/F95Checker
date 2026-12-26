#define TEST_SUITE "rpdl"
#include "test.h"

#include "rpdl/rpdl.h"

#define TORRENT(announce)                                                            \
    "d8:announce" announce "10:created by4:test4:infod6:lengthi12e4:name9:Game v1.0" \
    "12:piece lengthi16384e6:pieces0:ee"

static rpdl_check_t check(const char* data) {
    return rpdl_torrent_check(data, strlen(data));
}

TEST(torrent_check) {
    // Python's has_authenticated_tracker()
    CHECK_INT(check(TORRENT("45:https://tracker.rpdl.net/announce/abcdefgh123")), RPDL_CHECK_OK);
    CHECK_INT(check(TORRENT("33:https://tracker.rpdl.net/announce")), RPDL_CHECK_UNAUTHENTICATED);
    CHECK_INT(check(TORRENT("0:")), RPDL_CHECK_UNAUTHENTICATED);
    CHECK_INT(check("d4:infod4:name1:xee"), RPDL_CHECK_UNAUTHENTICATED);
    CHECK_INT(check("{\"error\":\"Token invalid.\"}"), RPDL_CHECK_UNAUTHENTICATED);
    CHECK_INT(check("{\"error\":\"Token expired. Log in again\"}"), RPDL_CHECK_UNAUTHENTICATED);
    CHECK_INT(check("{\"error\":\"Token not found.\"}"), RPDL_CHECK_UNAUTHENTICATED);
    CHECK_INT(check("{\"error\":\"Something else\"}"), RPDL_CHECK_UNKNOWN);
    CHECK_INT(check("{\"data\":{}}"), RPDL_CHECK_UNKNOWN);
    CHECK_INT(check("{nope"), RPDL_CHECK_UNKNOWN);
    // Not bencode, cut short, trailing data, too long strings, too deep
    CHECK_INT(check("<html></html>"), RPDL_CHECK_INVALID);
    CHECK_INT(check("d8:announce5:abc"), RPDL_CHECK_INVALID);
    CHECK_INT(check("d1:ai1ee1:x"), RPDL_CHECK_INVALID);
    CHECK_INT(check("d1:a99999999999999999999999:xe"), RPDL_CHECK_INVALID);
    CHECK_INT(check("d1:ai-ee"), RPDL_CHECK_INVALID);
    char deep[300] = "d1:a";
    for(size_t i = strlen(deep); i < sizeof(deep) - 1; i++) {
        deep[i] = 'l';
    }
    CHECK_INT(check(deep), RPDL_CHECK_INVALID);
    CHECK_INT(check(""), RPDL_CHECK_INVALID);
}

TEST(torrent_name) {
    m_string_t name;
    m_string_init(name);
    const char* torrent = TORRENT("4:abcd");
    CHECK(rpdl_torrent_name(torrent, strlen(torrent), name));
    CHECK_MSTR(name, "Game v1.0");
    CHECK(!rpdl_torrent_name("d4:infod6:lengthi1eee", 21, name));
    CHECK(!rpdl_torrent_name("d4:infoi1ee", 11, name));
    CHECK(!rpdl_torrent_name("nope", 4, name));
    m_string_clear(name);
}

TEST(search_query) {
    m_string_t out;
    m_string_init(out);
    rpdl_search_query("Tom & Jerry's Game: Part 2 [v1.0] é", out);
    CHECK_MSTR(out, "TomAndJerrysGamePart2v10");
    rpdl_search_query("", out);
    CHECK_MSTR(out, "");
    m_string_clear(out);
}

TEST(search_results) {
    json_object* json = json_tokener_parse(
        "{\"data\":{\"results\":[{\"torrent_id\":7,\"title\":\"Game\",\"file_size\":2048,"
        "\"seeders\":3,\"leechers\":\"1\",\"upload_date\":1700000000}]}}");
    json_object* invalid = json_tokener_parse(
        "{\"data\":{\"results\":[{\"torrent_id\":\"7\",\"title\":\"Game\"}]}}");
    rpdl_torrent_array_t out;
    rpdl_torrent_array_init(out);
    CHECK(rpdl_search_results(json, out));
    CHECK_INT(rpdl_torrent_array_size(out), 1);
    const rpdl_torrent_t* torrent = rpdl_torrent_array_get(out, 0);
    CHECK_INT((*torrent)->id, 7);
    CHECK_MSTR((*torrent)->title, "Game");
    CHECK_INT((*torrent)->size, 2048);
    CHECK_MSTR((*torrent)->seeders, "3");
    CHECK_MSTR((*torrent)->leechers, "1");
    CHECK_INT((*torrent)->date, 1700000000);
    rpdl_torrent_array_reset(out);
    CHECK(!rpdl_search_results(invalid, out));
    CHECK(!rpdl_search_results(NULL, out));
    rpdl_torrent_array_clear(out);
    json_object_put(json);
    json_object_put(invalid);
}

TEST(login) {
    json_object* ok = json_tokener_parse("{\"data\":{\"username\":\"User\",\"token\":\"t1\"}}");
    json_object* error = json_tokener_parse("{\"error\":\"Wrong password.\"}");
    m_string_t username, token, message;
    m_string_init(username);
    m_string_init(token);
    m_string_init(message);
    CHECK(rpdl_login_result(ok, username, token));
    CHECK_MSTR(username, "User");
    CHECK_MSTR(token, "t1");
    CHECK(!rpdl_login_result(error, username, token));
    rpdl_error_message(error, message);
    CHECK_MSTR(message, "Wrong password.");
    rpdl_error_message(ok, message);
    CHECK_MSTR(message, "");
    m_string_clear(username);
    m_string_clear(token);
    m_string_clear(message);
    json_object_put(ok);
    json_object_put(error);
}

TEST(downtime) {
    const char* page = "<html><title>Site Maintenance</title></html>";
    CHECK(rpdl_is_downtime(page, strlen(page)));
    CHECK(!rpdl_is_downtime("{}", 2));
}
