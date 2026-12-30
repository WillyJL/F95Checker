#define TEST_SUITE "rpc"
#include "test.h"

#include "app/app.h"
#include "rpc/rpc.h"

#include <fonts/fonts.h>

#include <stdatomic.h>

typedef struct {
    int32_t calls;
    rpc_method_t method;
    m_string_t path;
    m_string_t body;
} handled_t;

static void handler(void* ctx, rpc_request_t* request) {
    handled_t* handled = ctx;
    handled->calls++;
    handled->method = request->method;
    m_string_set_cstr(handled->path, request->path);
    m_string_set_cstrn(handled->body, request->body, request->body_size);
    if(strcmp(request->path, "/json") == 0) {
        request->content_type = "application/json";
        request->cache_control = "no-store";
        m_bstring_push_back_bytes(request->response, 2, "[]");
    } else if(strcmp(request->path, "/static") == 0) {
        request->static_response = "static";
        request->static_response_size = 6;
    } else if(strcmp(request->path, "/missing") == 0) {
        request->status = 404;
    }
}

typedef struct {
    uint16_t port;
    const char* request;
    m_string_t response;
    atomic_bool done;
} client_t;

static plat_thread_result_t client_thread(void* ctx) {
    client_t* client = ctx;
    plat_socket_t* socket = plat_socket_connect_local(client->port);
    if(socket != NULL) {
        plat_socket_send(socket, client->request, strlen(client->request), 5000);
        char buffer[1024];
        int64_t received;
        while((received = plat_socket_recv(socket, buffer, sizeof(buffer), 5000)) > 0) {
            m_string_cat_printf(client->response, "%.*s", (int)received, buffer);
        }
        plat_socket_close(socket);
    }
    atomic_store(&client->done, true);
    return 0;
}

// Sends a raw request while the main thread handles it
static void request(uint16_t port, const char* text, m_string_ptr response) {
    client_t client = {.port = port, .request = text};
    m_string_init(client.response);
    atomic_init(&client.done, false);
    plat_thread_t* thread = plat_thread_start("client", client_thread, &client, 256 * 1024);
    for(int32_t i = 0; i < 10000 && !atomic_load(&client.done); i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    plat_thread_join(thread, NULL, PLAT_TIMEOUT_FOREVER);
    m_string_swap(response, client.response);
    m_string_clear(client.response);
}

typedef struct {
    rpc_t* rpc;
    uint16_t port;
    handled_t handled;
    m_string_t response;
} fixture_t;

static void fixture_init(fixture_t* f) {
    m_string_init(f->handled.path);
    m_string_init(f->handled.body);
    f->handled.calls = 0;
    m_string_init(f->response);
    f->rpc = rpc_init(0, handler, &f->handled, NULL);
    f->port = rpc_port(f->rpc);
}

static void fixture_free(fixture_t* f) {
    rpc_free(f->rpc);
    m_string_clear(f->handled.path);
    m_string_clear(f->handled.body);
    m_string_clear(f->response);
}

static bool has(m_string_ptr response, const char* text) {
    return strstr(m_string_get_cstr(response), text) != NULL;
}

TEST(origins) {
    CHECK(rpc_origin_allowed(NULL));
    CHECK(rpc_origin_allowed(""));
    CHECK(rpc_origin_allowed("moz-extension://abc"));
    CHECK(rpc_origin_allowed("chrome-extension://abc"));
    CHECK(rpc_origin_allowed("safari-web-extension://abc"));
    CHECK(rpc_origin_allowed("https://f95zone.to"));
    CHECK(rpc_origin_allowed("https://www.f95zone.to"));
    CHECK(!rpc_origin_allowed("https://f95zone.to.evil.com"));
    CHECK(!rpc_origin_allowed("http://f95zone.to"));
    CHECK(!rpc_origin_allowed("https://example.com"));
}

TEST(get) {
    fixture_t f;
    fixture_init(&f);
    request(
        f.port,
        "GET /json HTTP/1.1\r\nHost: x\r\norigin: moz-extension://abc\r\n\r\n",
        f.response);
    const bool ok = m_string_start_with_str_p(f.response, "HTTP/1.0 200 OK\r\n");
    const bool cors = has(f.response, "Access-Control-Allow-Origin: moz-extension://abc\r\n") &&
                      has(f.response, "Vary: Origin\r\n");
    const bool type = has(f.response, "Content-Type: application/json\r\n");
    const bool cache = has(f.response, "Cache-Control: no-store\r\n");
    const bool body = has(f.response, "Content-Length: 2\r\n") &&
                      m_string_end_with_str_p(f.response, "\r\n\r\n[]");
    const int32_t calls = f.handled.calls;
    const bool get = f.handled.method == RPC_METHOD_GET;
    request(f.port, "GET /static HTTP/1.1\r\n\r\n", f.response);
    const bool static_body = has(f.response, "Content-Length: 6\r\n") &&
                             m_string_end_with_str_p(f.response, "\r\n\r\nstatic") &&
                             !has(f.response, "Access-Control");
    request(f.port, "GET /missing HTTP/1.1\r\n\r\n", f.response);
    const bool missing = m_string_start_with_str_p(f.response, "HTTP/1.0 404 Not Found\r\n") &&
                         has(f.response, "Content-Type: application/octet-stream\r\n");
    fixture_free(&f);
    CHECK(ok);
    CHECK(cors);
    CHECK(type);
    CHECK(cache);
    CHECK(body);
    CHECK_INT(calls, 1);
    CHECK(get);
    CHECK(static_body);
    CHECK(missing);
}

TEST(post) {
    fixture_t f;
    fixture_init(&f);
    request(
        f.port,
        "POST /games/add HTTP/1.1\r\nContent-Type: application/json\r\nContent-Length: 13\r\n\r\n"
        "[\"threads/1\"]",
        f.response);
    const bool ok = m_string_start_with_str_p(f.response, "HTTP/1.0 200 OK\r\n") &&
                    has(f.response, "Content-Length: 0\r\n");
    const bool post = f.handled.method == RPC_METHOD_POST;
    const bool path = m_string_equal_cstr_p(f.handled.path, "/games/add");
    const bool body = m_string_equal_cstr_p(f.handled.body, "[\"threads/1\"]");
    fixture_free(&f);
    CHECK(ok);
    CHECK(post);
    CHECK(path);
    CHECK(body);
}

TEST(denied) {
    fixture_t f;
    fixture_init(&f);
    request(f.port, "GET /json HTTP/1.1\r\nOrigin: https://example.com\r\n\r\n", f.response);
    const bool denied = m_string_start_with_str_p(f.response, "HTTP/1.0 403 Forbidden\r\n") &&
                        m_string_end_with_str_p(f.response, "Origin not allowed") &&
                        !has(f.response, "Access-Control");
    request(f.port, "OPTIONS /json HTTP/1.1\r\nOrigin: https://example.com\r\n\r\n", f.response);
    const bool options_denied = m_string_start_with_str_p(f.response, "HTTP/1.0 403");
    request(f.port, "DELETE /json HTTP/1.1\r\n\r\n", f.response);
    const bool unsupported = m_string_start_with_str_p(f.response, "HTTP/1.0 501");
    request(f.port, "garbage\r\n\r\n", f.response);
    const bool bad = m_string_start_with_str_p(f.response, "HTTP/1.0 400");
    const int32_t calls = f.handled.calls;
    fixture_free(&f);
    CHECK(denied);
    CHECK(options_denied);
    CHECK(unsupported);
    CHECK(bad);
    CHECK_INT(calls, 0);
}

TEST(options) {
    fixture_t f;
    fixture_init(&f);
    request(f.port, "OPTIONS /games HTTP/1.1\r\nOrigin: https://f95zone.to\r\n\r\n", f.response);
    const bool ok = m_string_start_with_str_p(f.response, "HTTP/1.0 200 ok\r\n") &&
                    has(f.response, "Access-Control-Allow-Origin: https://f95zone.to\r\n") &&
                    has(f.response, "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n") &&
                    has(f.response,
                        "Access-Control-Allow-Headers: X-Requested-With, Content-Type\r\n") &&
                    !has(f.response, "Private-Network");
    request(
        f.port,
        "OPTIONS /games HTTP/1.1\r\nOrigin: https://f95zone.to\r\n"
        "Access-Control-Request-Private-Network: true\r\n\r\n",
        f.response);
    const bool private_network = has(f.response, "Access-Control-Allow-Private-Network: true\r\n");
    const int32_t calls = f.handled.calls;
    fixture_free(&f);
    CHECK(ok);
    CHECK(private_network);
    CHECK_INT(calls, 0);
}

// Stopped while a request waits for the main thread, the handler is never called
TEST(free_pending) {
    fixture_t f;
    fixture_init(&f);
    client_t client = {.port = f.port, .request = "GET /json HTTP/1.1\r\n\r\n"};
    m_string_init(client.response);
    atomic_init(&client.done, false);
    plat_thread_t* thread = plat_thread_start("client", client_thread, &client, 256 * 1024);
    // Give the server time to read it and queue it, without running the queue
    plat_time_sleep_ms(300);
    rpc_free(f.rpc);
    plat_thread_join(thread, NULL, PLAT_TIMEOUT_FOREVER);
    plat_run_tick();
    const int32_t calls = f.handled.calls;
    const bool closed = m_string_empty_p(client.response);
    m_string_clear(client.response);
    m_string_clear(f.handled.path);
    m_string_clear(f.handled.body);
    m_string_clear(f.response);
    CHECK_INT(calls, 0);
    CHECK(closed);
}

// Stopping doesn't wait for the server's poll to time out
TEST(free_quick) {
    const plat_time_ms_t start = plat_time_get_mono_ms();
    for(int32_t i = 0; i < 3; i++) {
        rpc_t* rpc = rpc_init(0, handler, NULL, NULL);
        CHECK(rpc != NULL);
        // Waiting for connections by now
        plat_time_sleep_ms(20);
        rpc_free(rpc);
    }
    // 60 of them sleeping, polls would add 80 each
    CHECK(plat_time_get_mono_ms() - start < 150);
}

TEST(port_in_use) {
    fixture_t f;
    fixture_init(&f);
    m_string_t error;
    m_string_init(error);
    rpc_t* second = rpc_init(f.port, handler, &f.handled, error);
    const bool failed = second == NULL && !m_string_empty_p(error);
    m_string_clear(error);
    fixture_free(&f);
    CHECK(failed);
}

typedef struct {
    plat_path_t* dir;
    app_t* app;
    uint16_t port;
} app_fixture_t;

static void app_fixture_init(app_fixture_t* f) {
    f->dir = test_temp_dir_init();
    f->app = app_init(f->dir, NULL);
    plat_assert(f->app != NULL);
    f->app->rpc_port = 0;
    app_rpc_update(f->app);
    f->port = f->app->rpc != NULL ? rpc_port(f->app->rpc) : 0;
}

static void app_fixture_free(app_fixture_t* f) {
    app_free(f->app);
    test_temp_dir_free(f->dir);
}

static json_object* response_json(m_string_ptr response) {
    const char* body = strstr(m_string_get_cstr(response), "\r\n\r\n");
    return body != NULL ? json_tokener_parse(body + 4) : NULL;
}

TEST(app_games) {
    app_fixture_t f;
    app_fixture_init(&f);
    CHECK(f.port != 0);
    game_t* tabbed = app_game_create(f.app, 1);
    tab_ptr tab = app_tab_create(f.app);
    m_string_set_cstr(tab->icon, "T");
    tab->color = (ImColor4){1.0f, 0.5f, 0.0f, 1.0f};
    app_games_move_to_tab(f.app, &tabbed, 1, tab);
    m_string_set_cstr(tabbed->notes, "Some \"notes\" \u00e9\U000F0024");
    app_game_create(f.app, 2);
    f.app->settings->default_tab_is_new = true;

    m_string_t response;
    m_string_init(response);
    request(f.port, "GET /games HTTP/1.1\r\nOrigin: moz-extension://x\r\n\r\n", response);
    json_object* games = response_json(response);
    m_string_t seen;
    m_string_init(seen);
    for(size_t i = 0; i < json_object_array_length(games); i++) {
        json_object* game = json_object_array_get_idx(games, i);
        m_string_cat_printf(
            seen,
            "%d,%s,%s,%s|",
            json_object_get_int(json_object_object_get(game, "id")),
            json_object_get_string(json_object_object_get(game, "icon")),
            json_object_get_string(json_object_object_get(game, "color")),
            json_object_get_string(json_object_object_get(game, "notes")));
    }
    json_object_put(games);
    const bool json = has(response, "Content-Type: application/json\r\n");
    // Only ASCII like Python's json.dumps(), the integrated browser reads the body as bytes
    const bool escaped = has(response, "Some \\\"notes\\\" \\u00e9\\udb80\\udc24\"");
    bool ascii = true;
    for(size_t i = 0; i < m_string_size(response); i++) {
        ascii = ascii && (uint8_t)m_string_get_char(response, i) < 0x80;
    }
    m_string_clear(response);
    app_fixture_free(&f);

    CHECK(json);
    CHECK(escaped);
    CHECK(ascii);
    // 127.5 is truncated like Python
    CHECK_MSTR(
        seen,
        "1,T,#ff7f00ff,Some \"notes\" \u00e9\U000F0024|2," mdi_alert_decagram ",#FD5555,|");
    m_string_clear(seen);
}

TEST(app_settings) {
    app_fixture_t f;
    app_fixture_init(&f);
    f.app->settings->ext_icon_glow = true;
    f.app->settings->ext_highlight_tags = false;
    f.app->settings->tags_highlights[GAME_TAG_2D_GAME] = TAG_HIGHLIGHT_CRITICAL;
    f.app->settings->tags_highlights[GAME_TAG_ANIMATED] = TAG_HIGHLIGHT_POSITIVE;

    m_string_t response;
    m_string_init(response);
    request(f.port, "GET /settings HTTP/1.1\r\n\r\n", response);
    json_object* settings = response_json(response);
    const bool glow = json_object_get_boolean(json_object_object_get(settings, "icon_glow"));
    const bool highlight = json_object_get_boolean(
        json_object_object_get(settings, "highlight_tags"));
    json_object* highlights = json_object_object_get(settings, "tags_highlights");
    const int32_t count = json_object_object_length(highlights);
    const int32_t game_2d = json_object_get_int(json_object_object_get(highlights, "2d game"));
    const int32_t animated = json_object_get_int(json_object_object_get(highlights, "animated"));
    json_object_put(settings);

    request(f.port, "GET /assets/mdi-webfont.ttf HTTP/1.1\r\n\r\n", response);
    m_string_t length;
    m_string_init_printf(length, "Content-Length: %u\r\n", font_materialdesignicons_webfont_size);
    const bool font = has(response, "Content-Type: font/ttf\r\n") &&
                      has(response, "Cache-Control: public, max-age=3600\r\n") &&
                      has(response, m_string_get_cstr(length));
    m_string_clear(length);
    request(f.port, "GET /nothing HTTP/1.1\r\n\r\n", response);
    const bool missing = m_string_start_with_str_p(response, "HTTP/1.0 404");
    m_string_clear(response);
    app_fixture_free(&f);

    CHECK(glow);
    CHECK(!highlight);
    CHECK_INT(count, 2);
    CHECK_INT(game_2d, TAG_HIGHLIGHT_CRITICAL);
    CHECK_INT(animated, TAG_HIGHLIGHT_POSITIVE);
    CHECK(font);
    CHECK(missing);
}

static void post(uint16_t port, const char* path, const char* body, m_string_ptr response) {
    m_string_t text;
    m_string_init_printf(
        text,
        "POST %s HTTP/1.1\r\nContent-Length: %zu\r\n\r\n%s",
        path,
        strlen(body),
        body);
    request(port, m_string_get_cstr(text), response);
    m_string_clear(text);
}

TEST(app_actions) {
    app_fixture_t f;
    app_fixture_init(&f);
    m_string_t response;
    m_string_init(response);
    post(f.port, "/window/hide", "", response);
    post(f.port, "/window/refresh_styles", "", response);
    post(f.port, "/window/show", "", response);
    const bool ok = m_string_start_with_str_p(response, "HTTP/1.0 200");
    m_string_t requests;
    m_string_init(requests);
    for each(app_window_request_t*, request, app_window_request_list_t, f.app->window_requests) {
        m_string_cat_printf(requests, "%d", *request);
    }
    app_window_request_list_reset(f.app->window_requests);

    // Shown first unless added in the background, like Python
    f.app->settings->ext_background_add = false;
    post(f.port, "/games/add", "[\"https://f95zone.to/threads/a.1/\", \"threads/2\"]", response);
    const bool added = m_string_start_with_str_p(response, "HTTP/1.0 200");
    const size_t shown = app_window_request_list_size(f.app->window_requests);
    const size_t imports = app_import_list_size(f.app->imports);
    m_string_t threads;
    m_string_init(threads);
    if(imports == 1) {
        app_import_t* import = app_import_list_front(f.app->imports);
        for each(f95zone_thread_match_t*, match, f95zone_thread_match_array_t, (*import)->threads) {
            m_string_cat_printf(threads, "[%d]", (*match)->id);
        }
        m_string_cat_printf(threads, "%d", (*import)->force_summary);
    }
    app_window_request_list_reset(f.app->window_requests);
    app_import_list_reset(f.app->imports);
    f.app->settings->ext_background_add = true;
    post(f.port, "/games/add", "[\"threads/3\"]", response);
    const size_t background_shown = app_window_request_list_size(f.app->window_requests);
    const size_t background_imports = app_import_list_size(f.app->imports);
    app_import_list_reset(f.app->imports);

    post(f.port, "/games/add", "[\"nothing here\"]", response);
    const bool no_threads = m_string_start_with_str_p(response, "HTTP/1.0 200") &&
                            app_import_list_empty_p(f.app->imports);
    post(f.port, "/games/add", "{\"not\": \"a list\"}", response);
    const bool invalid = m_string_start_with_str_p(response, "HTTP/1.0 500");
    post(f.port, "/games/nothing", "", response);
    const bool missing = m_string_start_with_str_p(response, "HTTP/1.0 404");
    m_string_clear(response);
    app_fixture_free(&f);

    CHECK(ok);
    CHECK_MSTR(requests, "120");
    CHECK(added);
    CHECK_INT(shown, 1);
    CHECK_INT(imports, 1);
    CHECK_MSTR(threads, "[1][2]0");
    CHECK_INT(background_shown, 0);
    CHECK_INT(background_imports, 1);
    CHECK(no_threads);
    CHECK(invalid);
    CHECK(missing);
    m_string_clear(requests);
    m_string_clear(threads);
}

// Disabling stops it, a busy port tells the user like Python
TEST(app_enabled) {
    app_fixture_t f;
    app_fixture_init(&f);
    const uint16_t port = f.port;
    f.app->settings->rpc_enabled = false;
    app_setting_changed(f.app, DB_SETTINGS_COLUMN_rpc_enabled);
    const bool stopped = f.app->rpc == NULL && plat_socket_connect_local(port) == NULL;

    plat_socket_t* busy = plat_socket_listen_local(0, NULL, 0);
    f.app->rpc_port = plat_socket_port(busy);
    f.app->settings->rpc_enabled = true;
    app_setting_changed(f.app, DB_SETTINGS_COLUMN_rpc_enabled);
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    const bool error = f.app->rpc == NULL && msgbox != NULL &&
                       m_string_equal_cstr_p(msgbox->title, "RPC server error");
    if(msgbox != NULL) msgbox_free(msgbox);
    plat_socket_close(busy);
    app_fixture_free(&f);
    CHECK(stopped);
    CHECK(error);
}

typedef struct {
    uint16_t port;
    atomic_bool done;
    bool ok;
} poster_t;

static plat_thread_result_t poster_thread(void* ctx) {
    poster_t* poster = ctx;
    poster->ok = rpc_post_local(poster->port, "/window/show");
    atomic_store(&poster->done, true);
    return 0;
}

// A second instance shows the window of the running one
TEST(post_local) {
    app_fixture_t f;
    app_fixture_init(&f);
    poster_t poster = {.port = f.port};
    atomic_init(&poster.done, false);
    plat_thread_t* thread = plat_thread_start("poster", poster_thread, &poster, 256 * 1024);
    for(int32_t i = 0; i < 10000 && !atomic_load(&poster.done); i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    plat_thread_join(thread, NULL, PLAT_TIMEOUT_FOREVER);
    const bool shown = app_window_request_list_size(f.app->window_requests) == 1;
    const uint16_t port = f.port;
    app_fixture_free(&f);
    const bool nothing = !rpc_post_local(port, "/window/show");
    CHECK(poster.ok);
    CHECK(shown);
    CHECK(nothing);
}
