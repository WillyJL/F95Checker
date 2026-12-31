// For strcasestr()
#define _GNU_SOURCE
#define TEST_SUITE "webview"
#include "test.h"

#include "http_server.h"
#include "webview/webview.h"

#include <json-c/json.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int32_t count;
    webview_event_type_t types[16];
    m_string_t names[16];
    m_string_t values[16];
    bool closed;
    bool exited;
    int32_t code;
} events_t;

static void events_init(events_t* events) {
    *events = (events_t){};
    for(size_t i = 0; i < ARRAY_LEN(events->names); i++) {
        m_string_init(events->names[i]);
        m_string_init(events->values[i]);
    }
}

static void events_clear(events_t* events) {
    for(size_t i = 0; i < ARRAY_LEN(events->names); i++) {
        m_string_clear(events->names[i]);
        m_string_clear(events->values[i]);
    }
}

static void events_callback(void* ctx, webview_t* webview, const webview_event_t* event) {
    (void)webview;
    events_t* events = ctx;
    if(events->count < (int32_t)ARRAY_LEN(events->types)) {
        events->types[events->count] = event->type;
        m_string_set_cstr(events->names[events->count], event->name);
        m_string_set_cstr(events->values[events->count], event->value);
    }
    events->count++;
    if(event->type == WEBVIEW_EVENT_CLOSED) {
        events->closed = true;
        events->exited = event->exited;
        events->code = event->code;
    }
}

static void events_wait_closed(events_t* events) {
    for(int32_t i = 0; i < 10000 && !events->closed; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
}

// A shell script standing in for the webview executable
static void fake_exe(plat_path_t* dir, const char* script, m_string_ptr out) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "webview.sh");
    m_string_t text;
    m_string_init_printf(text, "#!/bin/sh\ncd '%s'\n%s\n", plat_path_cstr(dir), script);
    plat_path_write_text(path, text);
    plat_path_make_executable(path);
    m_string_set_cstr(out, plat_path_cstr(path));
    m_string_clear(text);
    plat_path_free(path);
}

static bool file_text(plat_path_t* dir, const char* name, m_string_ptr out) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    const bool ok = plat_path_read_text(path, out);
    plat_path_free(path);
    return ok;
}

static json_object* json_get(json_object* json, const char* key) {
    json_object* value = NULL;
    json_object_object_get_ex(json, key, &value);
    return value;
}

TEST(config) {
    const webview_cookie_t cookies[] = {{"xf_user", "1,abc"}, {"xf_csrf", "def"}};
    const webview_params_t params = {
        .action = WEBVIEW_ACTION_REDIRECT,
        .url = "https://f95zone.to/threads/1/",
        .width = 520,
        .height = 480,
        .has_pos = true,
        .x = -10,
        .y = 20,
        .buttons = true,
        .private_profile = true,
        .cookies_url = "https://f95zone.to",
        .cookies = cookies,
        .cookies_count = ARRAY_LEN(cookies),
        .xpath = "//a[\"quoted\"]",
        .css = ".f95dl-continue",
        .proxy = NET_PROXY_SOCKS5,
        .proxy_host = "127.0.0.1",
        .proxy_port = 1080,
        .proxy_username = "user",
        .style_bg = "#0a0a0a",
        .style_corner_radius = 6,
    };
    m_string_t config;
    m_string_init(config);
    webview_config(&params, config);
    const bool one_line = m_string_search_char(config, '\n') == M_STRING_FAILURE;
    json_object* json = json_tokener_parse(m_string_get_cstr(config));
    m_string_clear(config);

    CHECK(one_line);
    CHECK(json != NULL);
    CHECK_STR(json_object_get_string(json_get(json, "action")), "redirect");
    CHECK_STR(json_object_get_string(json_get(json, "url")), "https://f95zone.to/threads/1/");
    CHECK(json_get(json, "title") == NULL);
    CHECK_INT(json_object_get_int(json_object_array_get_idx(json_get(json, "size"), 1)), 480);
    CHECK_INT(json_object_get_int(json_object_array_get_idx(json_get(json, "pos"), 0)), -10);
    CHECK(json_object_get_boolean(json_get(json, "buttons")));
    CHECK(!json_object_get_boolean(json_get(json, "extension")));
    CHECK(json_object_get_boolean(json_get(json, "private")));
    json_object* cookies_json = json_get(json, "cookies");
    CHECK_STR(json_object_get_string(json_get(cookies_json, "url")), "https://f95zone.to");
    CHECK_STR(
        json_object_get_string(json_get(json_get(cookies_json, "values"), "xf_user")),
        "1,abc");
    CHECK_STR(json_object_get_string(json_get(json, "xpath")), "//a[\"quoted\"]");
    json_object* proxy = json_get(json, "proxy");
    CHECK_STR(json_object_get_string(json_get(proxy, "type")), "socks5");
    CHECK_INT(json_object_get_int(json_get(proxy, "port")), 1080);
    CHECK_STR(json_object_get_string(json_get(json_get(json, "style"), "bg")), "#0a0a0a");
    json_object_put(json);

    // No proxy and no cookies are left out
    m_string_init(config);
    webview_config(&(webview_params_t){.action = WEBVIEW_ACTION_OPEN}, config);
    json = json_tokener_parse(m_string_get_cstr(config));
    m_string_clear(config);
    CHECK(json_get(json, "proxy") == NULL);
    CHECK(json_get(json, "cookies") == NULL);
    json_object_put(json);
}

// Events in order, lines that aren't events skipped, then closed with the exit code
TEST(events) {
    plat_path_t* dir = test_temp_dir_init();
    m_string_t exe;
    m_string_init(exe);
    fake_exe(
        dir,
        "read config; printf '%s\\n' \"$config\" > config.json\n"
        "echo '{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"secret\"}'\n"
        "echo 'Qt says hi'\n"
        "echo '{\"event\":\"unknown\"}'\n"
        "echo '{\"event\":\"title_found\"}'\n"
        "printf '{\"event\":\"redirect\",'; sleep 0.1; echo '\"url\":\"https://example.com/\"}'\n"
        "echo '{\"event\":\"user_agent\",\"value\":\"Mozilla\"}'\n"
        "exit 3",
        exe);
    events_t events;
    events_init(&events);
    webview_t* webview = webview_start(
        m_string_get_cstr(exe),
        &(webview_params_t){.action = WEBVIEW_ACTION_COOKIES, .url = "https://f95zone.to/login/"},
        events_callback,
        &events);
    CHECK(webview != NULL);
    events_wait_closed(&events);
    m_string_t config;
    m_string_init(config);
    file_text(dir, "config.json", config);
    json_object* json = json_tokener_parse(m_string_get_cstr(config));
    m_string_clear(config);
    m_string_clear(exe);
    test_temp_dir_free(dir);

    CHECK(json != NULL);
    CHECK_STR(json_object_get_string(json_get(json, "url")), "https://f95zone.to/login/");
    json_object_put(json);
    CHECK(events.closed);
    CHECK_INT(events.count, 5);
    CHECK_INT(events.types[0], WEBVIEW_EVENT_COOKIE);
    CHECK_MSTR(events.names[0], "xf_user");
    CHECK_MSTR(events.values[0], "secret");
    CHECK_INT(events.types[1], WEBVIEW_EVENT_TITLE_FOUND);
    // Split across reads
    CHECK_INT(events.types[2], WEBVIEW_EVENT_REDIRECT);
    CHECK_MSTR(events.values[2], "https://example.com/");
    CHECK_INT(events.types[3], WEBVIEW_EVENT_USER_AGENT);
    CHECK_MSTR(events.values[3], "Mozilla");
    CHECK_INT(events.types[4], WEBVIEW_EVENT_CLOSED);
    CHECK(events.exited);
    CHECK_INT(events.code, 3);
    events_clear(&events);
}

// Detached ones end their output and are done with while they keep running
TEST(detach) {
    plat_path_t* dir = test_temp_dir_init();
    m_string_t exe;
    m_string_init(exe);
    fake_exe(
        dir,
        "read config; read message; printf '%s\\n' \"$message\" > message.json\n"
        "exec 1>&-; sleep 1",
        exe);
    events_t events;
    events_init(&events);
    webview_t* webview = webview_start(
        m_string_get_cstr(exe),
        &(webview_params_t){.action = WEBVIEW_ACTION_OPEN},
        events_callback,
        &events);
    CHECK(webview != NULL);
    webview_detach(webview);
    const plat_time_ms_t start = plat_time_get_mono_ms();
    events_wait_closed(&events);
    const plat_time_ms_t took = plat_time_get_mono_ms() - start;
    m_string_t message;
    m_string_init(message);
    file_text(dir, "message.json", message);
    m_string_clear(exe);
    test_temp_dir_free(dir);

    CHECK(events.closed);
    CHECK(!events.exited);
    CHECK(took < 1000);
    CHECK_MSTR(message, "{\"detach\":true}\n");
    m_string_clear(message);
    events_clear(&events);
}

// Freeing closes its stdin so it quits, and no events come after
TEST(free_closes) {
    plat_path_t* dir = test_temp_dir_init();
    m_string_t exe;
    m_string_init(exe);
    fake_exe(
        dir,
        "read config; cat > /dev/null; touch closed\n"
        "echo '{\"event\":\"title_found\"}'",
        exe);
    events_t events;
    events_init(&events);
    webview_t* webview = webview_start(
        m_string_get_cstr(exe),
        &(webview_params_t){.action = WEBVIEW_ACTION_OPEN},
        events_callback,
        &events);
    CHECK(webview != NULL);
    for(int32_t i = 0; i < 100; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    webview_free(webview);
    plat_path_t* closed = plat_path_dup(dir);
    plat_path_join(closed, "closed");
    bool saw_close = false;
    // Keeps ticking after, so its cleanup runs
    for(int32_t i = 0; i < 1000; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
        saw_close = saw_close || plat_path_is_file(closed);
    }
    plat_path_free(closed);
    m_string_clear(exe);
    test_temp_dir_free(dir);

    CHECK(saw_close);
    CHECK_INT(events.count, 0);
    events_clear(&events);
}

TEST(missing_exe) {
    events_t events;
    events_init(&events);
    webview_t* webview = webview_start(
        "/nonexistent/F95Checker-webview",
        &(webview_params_t){.action = WEBVIEW_ACTION_OPEN},
        events_callback,
        &events);
    const int err = errno;
    events_clear(&events);
    CHECK(webview == NULL);
    CHECK_INT(err, ENOENT);
}

#ifdef TEST_WEBVIEW_EXE
// The real one, the user agent needs no window or network
TEST(real_user_agent) {
    plat_path_t* dir = test_temp_dir_init();
    const char* home = getenv("HOME");
    m_string_t old_home;
    m_string_init_set_cstr(old_home, home != NULL ? home : "");
    setenv("HOME", plat_path_cstr(dir), 1);
    setenv("QT_QPA_PLATFORM", "offscreen", 1);
    events_t events;
    events_init(&events);
    webview_t* webview = webview_start(
        TEST_WEBVIEW_EXE,
        &(webview_params_t){.action = WEBVIEW_ACTION_USER_AGENT, .private_profile = true},
        events_callback,
        &events);
    events_wait_closed(&events);
    if(home != NULL) {
        setenv("HOME", m_string_get_cstr(old_home), 1);
    } else {
        unsetenv("HOME");
    }
    unsetenv("QT_QPA_PLATFORM");
    m_string_clear(old_home);
    test_temp_dir_free(dir);

    CHECK(webview != NULL);
    CHECK(events.closed);
    CHECK_INT(events.code, 0);
    CHECK_INT(events.types[0], WEBVIEW_EVENT_USER_AGENT);
    CHECK(strstr(m_string_get_cstr(events.values[0]), "QtWebEngine") != NULL);
    events_clear(&events);
}

static int32_t extension_handler(void* ctx, const char* path, m_string_ptr body) {
    UNUSED(ctx);
    if(strcmp(path, "/") == 0) {
        m_string_set_cstr(body, "<html><head><title>Page</title></head><body></body></html>");
        return 200;
    }
    // Adds a game like the buttons do once the extension is there
    if(strcmp(path, "/add") == 0) {
        m_string_set_cstr(
            body,
            "<html><head><title>Page</title><script>"
            "var poll = setInterval(() => {"
            "    if (typeof addGame === 'function') {"
            "        clearInterval(poll);"
            "        addGame('https://f95zone.to/threads/game.1/');"
            "    }"
            "}, 50);"
            "</script></head><body></body></html>");
        return 200;
    }
    if(strcmp(path, "/games/add") == 0) {
        return 200;
    }
    if(strcmp(path, "/games") == 0) {
        m_string_set_cstr(body, "[]");
        return 200;
    }
    if(strcmp(path, "/settings") == 0) {
        m_string_set_cstr(body, "{}");
        return 200;
    }
    return 404;
}

// Whether the integrated extension's requests reach the RPC server, with the request heads it got
static bool real_extension_requests(
    net_proxy_t proxy,
    const char* page,
    const char* const* paths,
    size_t paths_count,
    m_string_ptr heads) {
    plat_path_t* dir = test_temp_dir_init();
    const char* home = getenv("HOME");
    m_string_t old_home;
    m_string_init_set_cstr(old_home, home != NULL ? home : "");
    setenv("HOME", plat_path_cstr(dir), 1);
    setenv("QT_QPA_PLATFORM", "offscreen", 1);
    http_server_t http;
    http_server_init(&http, extension_handler, NULL);
    m_string_t url, page_url;
    m_string_init_printf(url, "http://127.0.0.1:%d", http.port);
    m_string_init_printf(page_url, "http://127.0.0.1:%d%s", http.port, page);
    events_t events;
    events_init(&events);
    webview_t* webview = webview_start(
        TEST_WEBVIEW_EXE,
        &(webview_params_t){
            .action = WEBVIEW_ACTION_OPEN,
            .url = m_string_get_cstr(page_url),
            .extension = true,
            .rpc_url = m_string_get_cstr(url),
            .private_profile = true,
            .software = true,
            .proxy = proxy,
            // Nothing listens there
            .proxy_host = "127.0.0.1",
            .proxy_port = 1,
        },
        events_callback,
        &events);
    bool requested = false;
    for(int32_t i = 0; i < 30000 && !requested && !events.closed; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
        plat_mutex_acquire(http.mutex, PLAT_TIMEOUT_FOREVER);
        requested = true;
        for(size_t j = 0; j < paths_count; j++) {
            m_string_t line;
            m_string_init_printf(line, "%s\n", paths[j]);
            requested = requested &&
                        strstr(m_string_get_cstr(http.requests), m_string_get_cstr(line)) != NULL;
            m_string_clear(line);
        }
        m_string_set(heads, http.heads);
        plat_mutex_release(http.mutex);
    }
    if(webview != NULL) webview_free(webview);
    events_wait_closed(&events);
    http_server_free(&http);
    if(home != NULL) {
        setenv("HOME", m_string_get_cstr(old_home), 1);
    } else {
        unsetenv("HOME");
    }
    unsetenv("QT_QPA_PLATFORM");
    m_string_clear(old_home);
    m_string_clear(url);
    m_string_clear(page_url);
    test_temp_dir_free(dir);
    events_clear(&events);
    return webview != NULL && requested;
}

static const char* const real_extension_data_paths[] = {"/games", "/settings"};

// Requests without a body (null in JavaScript) reach the RPC server too
TEST(real_extension_get) {
    m_string_t heads;
    m_string_init(heads);
    CHECK(real_extension_requests(
        NET_PROXY_NONE,
        "/",
        real_extension_data_paths,
        ARRAY_LEN(real_extension_data_paths),
        heads));
    m_string_clear(heads);
}

// The RPC server is local, so like Python the proxy is only for pages
TEST(real_extension_proxy) {
    m_string_t heads;
    m_string_init(heads);
    CHECK(real_extension_requests(
        NET_PROXY_HTTP,
        "/",
        real_extension_data_paths,
        ARRAY_LEN(real_extension_data_paths),
        heads));
    m_string_clear(heads);
}

// With the type a browser gives a string body, so Qt doesn't warn about guessing one
TEST(real_extension_post) {
    const char* const paths[] = {"/games/add"};
    m_string_t heads;
    m_string_init(heads);
    CHECK(real_extension_requests(NET_PROXY_NONE, "/add", paths, ARRAY_LEN(paths), heads));
    const char* post = strstr(m_string_get_cstr(heads), "POST /games/add ");
    CHECK(post != NULL);
    const char* end = post != NULL ? strstr(post, "\r\n\r\n") : NULL;
    const char* type = post != NULL ? strcasestr(post, "\r\nContent-Type: text/plain") : NULL;
    CHECK(type != NULL && end != NULL && type < end);
    m_string_clear(heads);
}
#endif
