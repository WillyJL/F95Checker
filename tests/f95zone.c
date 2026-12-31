#define TEST_SUITE "f95zone"
#include "test.h"

#include "f95zone/f95zone.h"

static f95zone_result_t classify(const char* data) {
    m_bstring_t body;
    m_bstring_init(body);
    m_bstring_push_back_bytes(body, strlen(data), data);
    f95zone_result_t result = f95zone_classify(body);
    m_bstring_clear(body);
    return result;
}

static f95zone_result_t classify_json(const char* data) {
    json_object* json = json_tokener_parse(data);
    f95zone_result_t result = f95zone_classify_json(json);
    json_object_put(json);
    return result;
}

static msgbox_t* page_msgbox(const char* data) {
    m_bstring_t body;
    m_bstring_init(body);
    m_bstring_push_back_bytes(body, strlen(data), data);
    msgbox_t* msgbox = f95zone_result_msgbox(f95zone_classify(body), body);
    m_bstring_clear(body);
    return msgbox;
}

static msgbox_t* json_msgbox(const char* data) {
    json_object* json = json_tokener_parse(data);
    msgbox_t* msgbox = f95zone_result_json_msgbox(f95zone_classify_json(json), json);
    json_object_put(json);
    return msgbox;
}

// Same lists as in Python's modules/api.py, keep in sync when they change
static const struct {
    const char* marker;
    f95zone_result_t result;
} markers[] = {
    {"<body data-template=\"error\">", F95ZONE_RESULT_FORUM_ERROR},
    {"<body data-template=\"f95rl_paused\">", F95ZONE_RESULT_RATE_LIMIT},
    {"<title>429 Too Many Requests</title>", F95ZONE_RESULT_RATE_LIMIT},
    {"<h1>429 Too Many Requests</h1>", F95ZONE_RESULT_RATE_LIMIT},
    {"<title>Error 429</title>", F95ZONE_RESULT_RATE_LIMIT},
    {"<title>DDoS-Guard</title>", F95ZONE_RESULT_RATE_LIMIT},
    {"<title>DDOS-GUARD</title>", F95ZONE_RESULT_RATE_LIMIT},
    {"(function(){window._cf_chl_opt = {", F95ZONE_RESULT_CAPTCHA},
    {"<title>Just a moment...</title>", F95ZONE_RESULT_CAPTCHA},
    {"<div id=\"cf-error-details\" class=\"p-0\">", F95ZONE_RESULT_DOWNTIME},
    {"<b>504 - Gateway Timeout .</b>", F95ZONE_RESULT_DOWNTIME},
    {"<title>502 Bad Gateway</title>", F95ZONE_RESULT_DOWNTIME},
    {"<title>Error 502</title>", F95ZONE_RESULT_DOWNTIME},
    {"An unexpected error occurred. Please try again later.", F95ZONE_RESULT_DOWNTIME},
    {"An unexpected database error occurred. Please try again later.\n<!--",
     F95ZONE_RESULT_DOWNTIME},
    {"<!-- Connection refused -->", F95ZONE_RESULT_DOWNTIME},
    {"<!-- Too many connections -->", F95ZONE_RESULT_DOWNTIME},
    {"<p>Automated backups are currently executing. During this time, the site will be "
     "unavailable</p>",
     F95ZONE_RESULT_DOWNTIME},
    {"<title>F95Zone :: Maintenance</title>", F95ZONE_RESULT_DOWNTIME},
    {"<title>F95Zone :: Scheduled Maintenance</title>", F95ZONE_RESULT_DOWNTIME},
    {"<script src=\"https://static.f95zone.to/assets/SamF95/ErrorPage", F95ZONE_RESULT_DOWNTIME},
    {"<div class=\"blockMessage\"><p>Please check back in 10 mins</p></div>",
     F95ZONE_RESULT_DOWNTIME},
    {"<a href=\"/login/\" data-xf-click=\"overlay\">Log in or register now.</a>",
     F95ZONE_RESULT_LOGIN_EXPIRED},
    {"<title>Log in | F95zone", F95ZONE_RESULT_LOGIN_EXPIRED},
    {"<form action=\"/login/login\" method=\"post\" class=\"block\"",
     F95ZONE_RESULT_LOGIN_EXPIRED},
};

TEST(markers) {
    m_string_t page;
    m_string_init(page);
    for(size_t i = 0; i < ARRAY_LEN(markers); i++) {
        CHECK_INT(classify(markers[i].marker), markers[i].result);
        m_string_printf(page, "<html>\n%s\n</html>", markers[i].marker);
        CHECK_INT(classify(m_string_get_cstr(page)), markers[i].result);
        // Cut short
        m_string_left(page, m_string_size(page) - strlen("\n</html>") - 1);
        CHECK_INT(classify(m_string_get_cstr(page)), F95ZONE_RESULT_OK);
    }
    m_string_clear(page);
}

TEST(normal_responses) {
    CHECK_INT(
        classify("<html><body data-template=\"thread_view\"></body></html>"),
        F95ZONE_RESULT_OK);
    CHECK_INT(classify("{\"status\":\"ok\"}"), F95ZONE_RESULT_OK);
    CHECK_INT(classify(""), F95ZONE_RESULT_DOWNTIME);
}

TEST(priority) {
    // Earlier kinds win, no matter where in the page they are
    m_string_t page;
    m_string_init(page);
    for(size_t i = 1; i < ARRAY_LEN(markers); i++) {
        m_string_printf(page, "%s%s", markers[i].marker, markers[i - 1].marker);
        CHECK_INT(classify(m_string_get_cstr(page)), markers[i - 1].result);
    }
    m_string_clear(page);
}

TEST(after_null_byte) {
    const char data[] = "a\0<title>Error 429</title>";
    m_bstring_t body;
    m_bstring_init(body);
    m_bstring_push_back_bytes(body, sizeof(data) - 1, data);
    CHECK_INT(f95zone_classify(body), F95ZONE_RESULT_RATE_LIMIT);
    m_bstring_clear(body);
}

static bool check_body(bool (*check)(const m_bstring_t body), const char* data) {
    m_bstring_t body;
    m_bstring_init(body);
    m_bstring_push_back_bytes(body, strlen(data), data);
    const bool result = check(body);
    m_bstring_clear(body);
    return result;
}

// What Python's request() looks for before the caller classifies the response
TEST(request_markers) {
    CHECK(check_body(f95zone_is_rate_limit, "<html><title>Error 429</title>"));
    CHECK(check_body(f95zone_is_rate_limit, "<body data-template=\"f95rl_paused\">"));
    CHECK(!check_body(f95zone_is_rate_limit, "<title>Just a moment...</title>"));
    CHECK(check_body(f95zone_is_captcha, "<title>Just a moment...</title>"));
    CHECK(check_body(f95zone_is_captcha, "(function(){window._cf_chl_opt = {"));
    CHECK(!check_body(f95zone_is_captcha, "<title>Error 429</title>"));
    CHECK(check_body(f95zone_is_logged_in, "<html>Latest updates</html>"));
    CHECK(!check_body(
        f95zone_is_logged_in,
        "<pre>Sorry, you have to be <a href=\"/login\">logged in</a> to access this page</a>"
        "</pre>"));
}

TEST(json) {
    CHECK_INT(classify_json("{\"status\":\"ok\",\"msg\":\"hi\"}"), F95ZONE_RESULT_OK);
    CHECK_INT(classify_json("{\"status\":1}"), F95ZONE_RESULT_OK);
    CHECK_INT(classify_json("{}"), F95ZONE_RESULT_OK);
    CHECK_INT(classify_json("[\"error\"]"), F95ZONE_RESULT_OK);
    CHECK_INT(classify_json("null"), F95ZONE_RESULT_OK);
    CHECK_INT(classify_json("{\"status\":\"error\"}"), F95ZONE_RESULT_API_ERROR);
    CHECK_INT(classify_json("{\"status\":\"error\",\"errors\":[\"a\"]}"), F95ZONE_RESULT_API_ERROR);
#define COOKIES_ERROR \
    "\"Cookies are required to use this site. You must accept them to continue using the site.\""
    CHECK_INT(
        classify_json("{\"status\":\"error\",\"errors\":[\"a\"," COOKIES_ERROR "]}"),
        F95ZONE_RESULT_LOGIN_EXPIRED);
    // Message is checked before errors
    CHECK_INT(
        classify_json("{\"status\":\"error\",\"msg\":\"a\",\"errors\":[" COOKIES_ERROR "]}"),
        F95ZONE_RESULT_API_ERROR);
    CHECK_INT(
        classify_json("{\"status\":\"error\",\"msg\":\"\",\"errors\":[" COOKIES_ERROR "]}"),
        F95ZONE_RESULT_LOGIN_EXPIRED);
}

TEST(forum_error_msgbox) {
    msgbox_t* msgbox = page_msgbox(
        "<html><body data-template=\"error\"><div class=\"blockMessage\">Not this</div>"
        "<div class=\"p-body-pageContent\">\n<div class=\"blockMessage\">\n\t"
        "The requested thread could not be found &amp; <a href=\"/\">more</a>.\n</div></div>");
    CHECK_INT(msgbox->level, MSGBOX_LEVEL_ERROR);
    CHECK_MSTR(msgbox->title, "F95zone forum error");
    CHECK_MSTR(
        msgbox->message,
        "The F95zone Forum returned a temporary error with the following message:\n"
        "The requested thread could not be found & more.");
    CHECK_MSTR(msgbox->more, "");
    msgbox_free(msgbox);

    const char* no_message = "<body data-template=\"error\">Oops";
    msgbox = page_msgbox(no_message);
    CHECK_MSTR(msgbox->title, "Forum error");
    CHECK_MSTR(msgbox->more, no_message);
    msgbox_free(msgbox);
}

TEST(result_msgbox) {
    static const struct {
        const char* page;
        const char* title;
    } cases[] = {
        {"<title>Error 429</title>", "Rate limit"},
        {"<title>Just a moment...</title>", "Cloudflare captcha"},
        {"", "Server downtime"},
        {"<title>Log in | F95zone", "Login expired"},
    };
    for(size_t i = 0; i < ARRAY_LEN(cases); i++) {
        msgbox_t* msgbox = page_msgbox(cases[i].page);
        CHECK_INT(msgbox->level, MSGBOX_LEVEL_WARN);
        CHECK_MSTR(msgbox->title, cases[i].title);
        msgbox_free(msgbox);
    }
}

TEST(json_msgbox) {
    msgbox_t* msgbox = json_msgbox("{\"status\":\"error\",\"msg\":\"Not allowed\"}");
    CHECK_INT(msgbox->level, MSGBOX_LEVEL_ERROR);
    CHECK_MSTR(msgbox->title, "F95zone API error");
    CHECK_MSTR(
        msgbox->message,
        "The F95zone API returned an 'error' status with the following message:\nNot allowed");
    CHECK(m_string_search(msgbox->more, "\"Not allowed\"") != M_STRING_FAILURE);
    msgbox_free(msgbox);

    msgbox = json_msgbox("{\"status\":\"error\",\"errors\":[\"One\",null,\"Two\"]}");
    CHECK_MSTR(
        msgbox->message,
        "The F95zone API returned an 'error' status with the following messages:\n"
        " - One\n - null\n - Two");
    msgbox_free(msgbox);

    msgbox = json_msgbox("{\"status\":\"error\"}");
    CHECK_MSTR(msgbox->message, "The F95zone API returned an 'error' status.");
    msgbox_free(msgbox);
}

// Matches as "title:id" joined by commas
static const char* thread_matches(const char* text) {
    static char buf[256];
    buf[0] = '\0';
    f95zone_thread_match_array_t matches;
    f95zone_thread_match_array_init(matches);
    f95zone_extract_thread_matches(text, matches);
    for each(f95zone_thread_match_t*, match, f95zone_thread_match_array_t, matches) {
        const size_t len = strlen(buf);
        snprintf(
            &buf[len],
            sizeof(buf) - len,
            "%s%s:%d",
            len ? "," : "",
            m_string_get_cstr((*match)->title),
            (*match)->id);
    }
    f95zone_thread_match_array_clear(matches);
    return buf;
}

TEST(thread_matches) {
    CHECK_STR(thread_matches(""), "");
    CHECK_STR(thread_matches("some game name"), "");
    CHECK_STR(
        thread_matches("https://f95zone.to/threads/sky-resort-3.12345/"),
        "sky-resort-3:12345");
    CHECK_STR(thread_matches("https://f95zone.to/threads/12345/"), ":12345");
    CHECK_STR(thread_matches("f95zone.to/threads/title.123/post-456"), "title:123");
    // A dot without digits after it isn't a title, but any digits after one are an id
    CHECK_STR(thread_matches("threads/v1.0/threads/7"), "v1:0,:7");
    CHECK_STR(thread_matches("threads/v.x/threads/7"), ":7");
    CHECK_STR(thread_matches("threads/1.2"), "1:2");
    CHECK_STR(thread_matches("threads/a.1 threads/b.2\nthreads/3"), "a:1,b:2,:3");
    CHECK_STR(thread_matches("threads/title.99999999999/"), "");
    CHECK_STR(thread_matches("Threads/title.1/"), "");
}

TEST(urls) {
    m_string_t domain;
    m_string_init(domain);
    f95zone_url_domain("https://attachments.f95zone.to/2024/01/a.png", domain);
    CHECK_STR(m_string_get_cstr(domain), "attachments.f95zone.to");
    f95zone_url_domain("http://i.imgur.com", domain);
    CHECK_STR(m_string_get_cstr(domain), "i.imgur.com");
    f95zone_url_domain("ftp://example.com/a", domain);
    CHECK_STR(m_string_get_cstr(domain), "");
    m_string_clear(domain);

    CHECK(f95zone_is_url("https://f95zone.to/threads/1/"));
    CHECK(f95zone_is_url("https://attachments.f95zone.ninja/a.png"));
    CHECK(f95zone_is_url("http://f95zone.com/"));
    CHECK(!f95zone_is_url("https://f95zone.to"));
    CHECK(!f95zone_is_url("https://i.imgur.com/f95zone.to/a.png"));
    CHECK(!f95zone_is_url("https://f95zone.to.example.com/a"));
}

static void thread_ids(f95zone_thread_match_array_ptr matches, m_string_ptr out) {
    m_string_reset(out);
    for each(f95zone_thread_match_t*, match, f95zone_thread_match_array_t, matches) {
        m_string_cat_printf(out, "[%d]", (*match)->id);
    }
}

TEST(bookmarks) {
    static const char html
        [] = "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n"
             "<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n"
             "<DL><p>\n"
             "    <DT><H3>Games</H3>\n"
             "    <DL><p>\n"
             "        <DT><A HREF=\"https://f95zone.to/threads/some-game.123/\">Some Game</A>\n"
             "        <DT><A HREF=\"https://example.com/\">Other</A>\n"
             "        <DT><A HREF=\"https://f95zone.to/threads/456/post-7\" ICON=\"data:x\">Id</A>\n"
             "    </DL><p>\n"
             "    <DT><LINK href=\"https://f95zone.to/threads/789\">\n"
             "</DL>\n";
    f95zone_thread_match_array_t matches;
    f95zone_thread_match_array_init(matches);
    f95zone_extract_bookmarks(html, sizeof(html) - 1, matches);
    m_string_t ids;
    m_string_init(ids);
    thread_ids(matches, ids);
    f95zone_extract_bookmarks("", 0, matches);
    const size_t after_empty = f95zone_thread_match_array_size(matches);
    f95zone_thread_match_array_clear(matches);
    CHECK_MSTR(ids, "[123][456][789]");
    CHECK_INT(after_empty, 3);
    m_string_clear(ids);
}

TEST(url_shortcut) {
    const char* shortcuts[] = {
        ("[{000214A0-0000-0000-C000-000000000046}]\r\nProp3=19,11\r\n"
         "[InternetShortcut]\r\nIDList=\r\nURL=https://f95zone.to/threads/some-game.123/\r\n"),
        "[InternetShortcut]\n  url :  https://f95zone.to/threads/456/\n",
        "[Other]\nURL=https://f95zone.to/threads/789/\n",
        "[InternetShortcut]\nURL=https://example.com/\n",
        "; just a comment\n",
    };
    m_string_t ids;
    m_string_init(ids);
    m_string_t all;
    m_string_init(all);
    f95zone_thread_match_array_t matches;
    f95zone_thread_match_array_init(matches);
    for(size_t i = 0; i < ARRAY_LEN(shortcuts); i++) {
        f95zone_thread_match_array_reset(matches);
        f95zone_extract_url_shortcut(shortcuts[i], matches);
        thread_ids(matches, ids);
        m_string_cat_printf(all, "%s|", m_string_get_cstr(ids));
    }
    f95zone_thread_match_array_clear(matches);
    m_string_clear(ids);
    CHECK_MSTR(all, "[123]|[456]||||");
    m_string_clear(all);
}

static f95zone_notifs_t notifs_parse(const char* data, int64_t* alerts, int64_t* inbox) {
    json_object* json = json_tokener_parse(data);
    *alerts = -1;
    *inbox = -1;
    const f95zone_notifs_t result = f95zone_notifs_parse(json, alerts, inbox);
    json_object_put(json);
    return result;
}

TEST(notifs_parse) {
    int64_t alerts;
    int64_t inbox;
    CHECK_INT(
        notifs_parse(
            "{\"visitor\":{\"alerts_unviewed\":\"1,234\",\"conversations_unread\":\"5.6\"}}",
            &alerts,
            &inbox),
        F95ZONE_NOTIFS_OK);
    CHECK_INT(alerts, 1234);
    CHECK_INT(inbox, 56);
    CHECK_INT(
        notifs_parse(
            "{\"visitor\":{\"alerts_unviewed\":\" 0 \",\"conversations_unread\":\"0\"}}",
            &alerts,
            &inbox),
        F95ZONE_NOTIFS_OK);
    CHECK_INT(alerts, 0);
    CHECK_INT(notifs_parse("{\"status\":\"ok\"}", &alerts, &inbox), F95ZONE_NOTIFS_NO_VISITOR);
    CHECK_INT(notifs_parse("[]", &alerts, &inbox), F95ZONE_NOTIFS_NO_VISITOR);
    // Python reads them as strings
    CHECK_INT(
        notifs_parse(
            "{\"visitor\":{\"alerts_unviewed\":1,\"conversations_unread\":\"0\"}}",
            &alerts,
            &inbox),
        F95ZONE_NOTIFS_INVALID);
    CHECK_INT(
        notifs_parse(
            "{\"visitor\":{\"alerts_unviewed\":\"1a\",\"conversations_unread\":\"0\"}}",
            &alerts,
            &inbox),
        F95ZONE_NOTIFS_INVALID);
    CHECK_INT(
        notifs_parse("{\"visitor\":{\"alerts_unviewed\":\"1\"}}", &alerts, &inbox),
        F95ZONE_NOTIFS_INVALID);
    CHECK_INT(
        notifs_parse(
            "{\"visitor\":{\"alerts_unviewed\":\"\",\"conversations_unread\":\"0\"}}",
            &alerts,
            &inbox),
        F95ZONE_NOTIFS_INVALID);
}

TEST(notifs_message) {
    m_string_t text;
    m_string_init_set_cstr(text, "old");
    f95zone_notifs_message(0, 0, text);
    CHECK_STR(m_string_get_cstr(text), "");
    f95zone_notifs_message(1, 0, text);
    CHECK_STR(m_string_get_cstr(text), "You have 1 unread alert!");
    f95zone_notifs_message(3, 0, text);
    CHECK_STR(m_string_get_cstr(text), "You have 3 unread alerts!");
    f95zone_notifs_message(0, 1, text);
    CHECK_STR(m_string_get_cstr(text), "You have 1 unread direct message!");
    f95zone_notifs_message(0, 2, text);
    CHECK_STR(m_string_get_cstr(text), "You have 2 unread direct messages!");
    f95zone_notifs_message(1, 1, text);
    CHECK_STR(
        m_string_get_cstr(text),
        "You have 2 unread notifications!\n(1 alert and 1 direct message)");
    f95zone_notifs_message(2, 3, text);
    CHECK_STR(
        m_string_get_cstr(text),
        "You have 5 unread notifications!\n(2 alerts and 3 direct messages)");
    m_string_clear(text);
}

static bool list_threads(const char* page, f95zone_list_t list, m_string_ptr ids) {
    f95zone_thread_match_array_t threads;
    f95zone_thread_match_array_init(threads);
    const bool more = f95zone_list_threads(page, strlen(page), list, threads);
    m_string_reset(ids);
    for each(f95zone_thread_match_t*, thread, f95zone_thread_match_array_t, threads) {
        m_string_cat_printf(ids, "%d,", (*thread)->id);
    }
    f95zone_thread_match_array_clear(threads);
    return more;
}

// Like Python's F95zone watched and bookmarks imports
TEST(list_threads) {
    m_string_t ids;
    m_string_init(ids);

    CHECK(list_threads(
        "<div class=\"p-body-pageContent\">"
        "<div class=\"f95wg-row\"><div class=\"f95wg-row-title\">"
        "<a href=\"/threads/game.12/unread\">Game</a><a href=\"/threads/99/\">x</a></div></div>"
        "<div class=\"f95wg-row\"><div class=\"f95wg-row-title\">No link</div></div>"
        "<div class=\"f95wg-row\"><div class=\"f95wg-row-title\">"
        "<a href=\"https://f95zone.to/threads/34/\">Other</a></div></div>"
        "</div>"
        "<div class=\"f95wg-row\"><div class=\"f95wg-row-title\">"
        "<a href=\"/threads/56/\">Outside</a></div></div>",
        F95ZONE_LIST_NEW,
        ids));
    CHECK_STR(m_string_get_cstr(ids), "12,34,");
    CHECK(!list_threads("<div class=\"p-body-pageContent\"></div>", F95ZONE_LIST_NEW, ids));
    CHECK_STR(m_string_get_cstr(ids), "");

    CHECK(list_threads(
        "<div class=\"p-body-pageContent\"><div class=\"structItemContainer\">"
        "<div class=\"structItem-title\" uix-href=\"/threads/a.1/\"><a href=\"/threads/9/\">A</a>"
        "</div><div class=\"structItem-title\" uix-href=\"/threads/2/page-3\">B</div>"
        "</div></div>",
        F95ZONE_LIST_WATCHED,
        ids));
    CHECK_STR(m_string_get_cstr(ids), "1,2,");
    CHECK(!list_threads(
        "<div class=\"p-body-pageContent\"><div class=\"structItemContainer\"> </div></div>",
        F95ZONE_LIST_WATCHED,
        ids));
    CHECK(!list_threads("<div class=\"p-body-pageContent\"></div>", F95ZONE_LIST_WATCHED, ids));
    CHECK(!list_threads("<html>Error</html>", F95ZONE_LIST_WATCHED, ids));

    CHECK(list_threads(
        "<div class=\"p-body-pageContent\"><ol class=\"listPlain\">"
        "<li><div class=\"contentRow-title\"><a href=\"/threads/7/post-8\">Post</a></div></li>"
        "<li><div class=\"contentRow-title\"><a href=\"/members/x.5/\">Member</a></div></li>"
        "</ol></div>",
        F95ZONE_LIST_BOOKMARKS,
        ids));
    CHECK_STR(m_string_get_cstr(ids), "7,");
    CHECK(!list_threads(
        "<div class=\"p-body-pageContent\"><ol class=\"listPlain\"></ol></div>",
        F95ZONE_LIST_BOOKMARKS,
        ids));

    m_string_clear(ids);
}

// Outputs of Python's latest_updates_search_sanitize_query()
TEST(search_sanitize) {
    m_string_t out;
    m_string_init(out);
    static const char* const cases[][2] = {
        {"The Witcher's Tale: Part 1", "Witcher Tale Part 1"},
        {"H\u00e9llo  w\u00f6rld ... the end", "H llo w rld end"},
        {"a an the", ""},
        {"", ""},
        {"Summertime Saga!!! (v0.20) [DarkCookie]", "Summertime Saga v0 20 [DarkCoo"},
        {"Rock\u2019s band", "Rock band"},
        {"one two three four five six seven eight", "one two three four five six"},
        {"Thisisaverylongwordthatgoesonandonforever more", "Thisisaverylongwordthatgoesona"},
        {"abcdefghijklmnopqrstuvwxyz abcd efgh", "abcdefghijklmnopqrstuvwxyz abc"},
        {"abcdefghijklmnopqrstuvwxyz the", "abcdefghijklmnopqrstuvwxyz"},
        {"x.. y ..z", "x y z"},
        {"tab\there\nnew", "tab here new"},
        {"\u65e5\u672c\u8a9e game", "game"},
    };
    for(size_t i = 0; i < ARRAY_LEN(cases); i++) {
        f95zone_search_sanitize(cases[i][0], out);
        CHECK_STR(m_string_get_cstr(out), cases[i][1]);
    }
    m_string_clear(out);
}

TEST(search_results) {
    json_object* login = json_tokener_parse(
        "{\"status\":\"error\",\"msg\":\"You have to be logged in to see Latest Updates.\"}");
    json_object* other_error = json_tokener_parse("{\"status\":\"error\",\"msg\":\"Other\"}");
    json_object* results = json_tokener_parse(
        "{\"status\":\"ok\",\"msg\":{\"data\":[{\"title\":\"A\",\"creator\":\"Dev\","
        "\"thread_id\":12},{\"title\":\"B\",\"creator\":null,\"thread_id\":\"34\"}]}}");
    json_object* invalid = json_tokener_parse(
        "{\"status\":\"ok\",\"msg\":{\"data\":[{\"title\":\"A\",\"thread_id\":\"x\"}]}}");
    f95zone_search_result_array_t out;
    f95zone_search_result_array_init(out);

    CHECK(f95zone_search_needs_login(login));
    CHECK(!f95zone_search_needs_login(other_error));
    CHECK(!f95zone_search_needs_login(results));
    CHECK(!f95zone_search_results(login, out));
    CHECK(f95zone_search_results(results, out));
    CHECK_INT(f95zone_search_result_array_size(out), 2);
    if(f95zone_search_result_array_size(out) == 2) {
        const f95zone_search_result_t* a = f95zone_search_result_array_get(out, 0);
        const f95zone_search_result_t* b = f95zone_search_result_array_get(out, 1);
        CHECK_STR(m_string_get_cstr((*a)->title), "A");
        CHECK_STR(m_string_get_cstr((*a)->creator), "Dev");
        CHECK_INT((*a)->id, 12);
        CHECK_STR(m_string_get_cstr((*b)->creator), "");
        CHECK_INT((*b)->id, 34);
    }
    f95zone_search_result_array_reset(out);
    CHECK(!f95zone_search_results(invalid, out));

    f95zone_search_result_array_clear(out);
    json_object_put(login);
    json_object_put(other_error);
    json_object_put(results);
    json_object_put(invalid);
}

TEST(ddl_list) {
    json_object* json = json_tokener_parse(
        "{\"status\":\"ok\",\"msg\":{\"session\":\"s1\",\"files\":{"
        "\"[SPOILER=Win/Linux]\":{\"Game v1\":{\"file_id\":\"f1\",\"filename\":\"Game-1.zip\","
        "\"size\":\"2048\",\"date\":\"2024-03-05\",\"hash\":\"ABC\"},\"Old\":\"Old.zip\"},"
        "\"Mac\":{\"Game Mac\":{\"file_id\":7,\"filename\":\"Game-mac.zip\",\"size\":10,"
        "\"date\":\"bad\",\"hash\":\"def\"}}}}}");
    f95zone_ddl_section_array_t sections;
    f95zone_ddl_section_array_init(sections);
    m_string_t session;
    m_string_init(session);

    CHECK_INT(f95zone_ddl_list(json, sections, session), F95ZONE_DDL_OK);
    CHECK_MSTR(session, "s1");
    CHECK_INT(f95zone_ddl_section_array_size(sections), 2);
    const f95zone_ddl_section_t* win = f95zone_ddl_section_array_get(sections, 0);
    CHECK_MSTR((*win)->name, "Win/Linux");
    CHECK_INT(f95zone_ddl_file_array_size((*win)->files), 2);
    const f95zone_ddl_file_t* file = f95zone_ddl_file_array_get((*win)->files, 0);
    CHECK_MSTR((*file)->id, "f1");
    CHECK_MSTR((*file)->title, "Game v1");
    CHECK_MSTR((*file)->filename, "Game-1.zip");
    CHECK_INT((*file)->size, 2048);
    CHECK_INT((*file)->date, 1709640000);
    CHECK_MSTR((*file)->sha1, "ABC");
    // Only a placeholder
    const f95zone_ddl_file_t* old = f95zone_ddl_file_array_get((*win)->files, 1);
    CHECK_MSTR((*old)->id, "");
    CHECK_MSTR((*old)->title, "Old");
    CHECK_MSTR((*old)->filename, "Old.zip");
    const f95zone_ddl_section_t* mac = f95zone_ddl_section_array_get(sections, 1);
    CHECK_MSTR((*mac)->name, "Mac");
    const f95zone_ddl_file_t* mac_file = f95zone_ddl_file_array_get((*mac)->files, 0);
    CHECK_MSTR((*mac_file)->id, "7");
    CHECK_INT((*mac_file)->date, 0);
    json_object_put(json);

    const struct {
        const char* json;
        f95zone_ddl_t result;
    } cases[] = {
        {"{\"status\":\"ok\",\"msg\":{\"session\":\"s\",\"files\":[]}}", F95ZONE_DDL_OK},
        {"{\"status\":\"error\",\"msg\":\"Not logged in\"}", F95ZONE_DDL_NOT_LOGGED_IN},
        {"{\"status\":\"error\",\"msg\":\"Not a donor\"}", F95ZONE_DDL_NOT_DONOR},
        {"{\"status\":\"error\",\"msg\":\"Other\"}", F95ZONE_DDL_ERROR},
        {"{\"status\":\"ok\",\"msg\":{\"files\":{}}}", F95ZONE_DDL_INVALID},
        {"{\"status\":\"ok\",\"msg\":{\"session\":\"s\",\"files\":{\"A\":{\"B\":{}}}}}",
         F95ZONE_DDL_INVALID},
        {"[]", F95ZONE_DDL_INVALID},
    };
    for(size_t i = 0; i < ARRAY_LEN(cases); i++) {
        f95zone_ddl_section_array_reset(sections);
        json = json_tokener_parse(cases[i].json);
        CHECK_INT(f95zone_ddl_list(json, sections, session), cases[i].result);
        json_object_put(json);
    }
    f95zone_ddl_section_array_clear(sections);
    m_string_clear(session);
}

TEST(ddl_link) {
    json_object* json = json_tokener_parse(
        "{\"status\":\"ok\",\"msg\":{\"url\":\"https://dl/x\",\"cookie\":{\"a\":\"1\"}}}");
    json_object* invalid = json_tokener_parse("{\"status\":\"ok\",\"msg\":{}}");
    m_string_t url;
    m_string_init(url);
    cookie_dict_t cookies;
    cookie_dict_init(cookies);
    CHECK(f95zone_ddl_link(json, url, cookies));
    CHECK_MSTR(url, "https://dl/x");
    CHECK_INT(cookie_dict_size(cookies), 1);
    m_string_t key;
    m_string_init_set_cstr(key, "a");
    const m_string_t* value = cookie_dict_get(cookies, key);
    CHECK(value != NULL && m_string_equal_cstr_p(*value, "1"));
    CHECK(!f95zone_ddl_link(invalid, url, cookies));
    m_string_clear(key);
    m_string_clear(url);
    cookie_dict_clear(cookies);
    json_object_put(json);
    json_object_put(invalid);
}
