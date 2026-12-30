#define TEST_SUITE "f95zone_session"
#include "test.h"

#include "http_server.h"

#include "app/_app.h"

#if PLAT_OS != PLAT_OS_WINDOWS

#include <sys/stat.h>

#define CAPTCHA_PAGE   "<html><title>Just a moment...</title></html>"
#define RATELIMIT_PAGE "<html><title>429 Too Many Requests</title></html>"
#define LOGGED_OUT_PAGE \
    "<pre>Sorry, you have to be <a href=\"/login\">logged in</a> to access this page</a></pre>"

typedef enum {
    SERVER_OK,
    // The first `count` requests
    SERVER_CAPTCHA,
    SERVER_RATELIMIT,
    SERVER_RATELIMIT_PAGE,
    SERVER_LOGGED_OUT,
} server_mode_t;

typedef struct {
    server_mode_t mode;
    int32_t count;
    int32_t served;
    // Notifications endpoint responses in order, the last one repeats
    const char* const* notifs;
    size_t notifs_count;
    size_t notifs_served;
    // Latest updates pages that say to log in, before the others
    int32_t logged_out;
    // For thread pages
    const char* page;
    // Watched threads and bookmarks pages by path, pairs of path and body, others are empty
    const char* const* lists;
    size_t lists_count;
    // Latest Updates searches that say to log in, before the results
    int32_t search_logged_out;
    // Donor DDL endpoint responses in order, the last one repeats
    const char* const* ddl;
    size_t ddl_count;
    size_t ddl_served;
} server_t;

static int32_t server_handler(void* ctx, const char* path, m_string_ptr body) {
    server_t* server = ctx;
    if(server->notifs_count > 0 && strncmp(path, "/direct-messages/popup", 22) == 0) {
        server->served++;
        const size_t i = MIN(server->notifs_served++, server->notifs_count - 1);
        m_string_set_cstr(body, server->notifs[i]);
        return 200;
    }
    if(strncmp(path, "/sam/latest_alpha/latest_data.php?", 34) == 0) {
        if(server->mode == SERVER_RATELIMIT && server->served++ < server->count) {
            return 429;
        }
        if(server->mode != SERVER_RATELIMIT) server->served++;
        if(server->search_logged_out > 0) {
            server->search_logged_out--;
            m_string_set_cstr(
                body,
                "{\"status\":\"error\",\"msg\":\"You have to be logged in to see Latest "
                "Updates.\"}");
        } else {
            m_string_set_cstr(
                body,
                "{\"status\":\"ok\",\"msg\":{\"data\":[{\"title\":\"Found\",\"creator\":"
                "\"Dev\",\"thread_id\":42}]}}");
        }
        return 200;
    }
    if(server->ddl_count > 0 && strcmp(path, "/sam/dddl.php?raw=1") == 0) {
        server->served++;
        const size_t i = MIN(server->ddl_served++, server->ddl_count - 1);
        m_string_set_cstr(body, server->ddl[i]);
        return 200;
    }
    if(strncmp(path, "/files/", 7) == 0) {
        m_string_set_cstr(body, "file content");
        return 200;
    }
    if(strncmp(path, "/watched/threads?", 17) == 0) {
        server->served++;
        m_string_set_cstr(body, "<div class=\"p-body-pageContent\"></div>");
        for(size_t i = 0; i + 1 < server->lists_count; i += 2) {
            if(strcmp(path, server->lists[i]) == 0) m_string_set_cstr(body, server->lists[i + 1]);
        }
        return 200;
    }
    if(server->page != NULL && strncmp(path, "/threads/", 9) == 0) {
        server->served++;
        m_string_set_cstr(body, server->page);
        return 200;
    }
    if(server->logged_out > 0 && strcmp(path, "/sam/latest_alpha/") == 0) {
        server->served++;
        server->logged_out--;
        m_string_set_cstr(body, LOGGED_OUT_PAGE);
        return 200;
    }
    const bool special = server->served++ < server->count;
    m_string_set_cstr(body, "ok");
    if(!special) return 200;
    switch(server->mode) {
    case SERVER_OK:
        break;
    case SERVER_CAPTCHA:
        m_string_set_cstr(body, CAPTCHA_PAGE);
        return 403;
    case SERVER_RATELIMIT:
        m_string_set_cstr(body, "slow down");
        return 429;
    case SERVER_RATELIMIT_PAGE:
        m_string_set_cstr(body, RATELIMIT_PAGE);
        return 200;
    case SERVER_LOGGED_OUT:
        m_string_set_cstr(body, LOGGED_OUT_PAGE);
        return 200;
    }
    return 200;
}

typedef struct {
    plat_path_t* dir;
    app_t* app;
    http_server_t http;
    server_t server;
    m_string_t host;
    plat_path_t* webview;
    // Every config the fake webview was started with, one per line
    plat_path_t* configs;
} fixture_t;

typedef struct {
    bool done;
    net_error_t error;
    int32_t status;
    m_string_t body;
} result_t;

typedef struct {
    bool done;
    app_f95zone_login_t result;
} login_result_t;

static plat_path_t* fixture_path(fixture_t* f, const char* name) {
    plat_path_t* path = plat_path_dup(f->dir);
    plat_path_join(path, name);
    return path;
}

static void fixture_write(fixture_t* f, const char* name, const char* text) {
    plat_path_t* path = fixture_path(f, name);
    plat_path_write_raw(path, text, strlen(text));
    plat_path_free(path);
}

// The fake webview reports a user agent, and for the cookies action prints events.txt, then
// stays open if there is a hold file
static void fixture_init(fixture_t* f, server_mode_t mode, int32_t count) {
    f->dir = test_temp_dir_init();
    f->app = app_init(f->dir, NULL);
    plat_assert(f->app != NULL);
    f->server = (server_t){.mode = mode, .count = count};
    http_server_init(&f->http, server_handler, &f->server);
    m_string_init_printf(f->host, "http://127.0.0.1:%d", f->http.port);
    f->app->f95zone_host = m_string_get_cstr(f->host);
    f->app->window_hidden = false;
    app_f95zone_set_waits(f->app, 5000, 120000, 0);

    f->webview = fixture_path(f, "webview.sh");
    f->configs = fixture_path(f, "configs.txt");
    fixture_write(
        f,
        "webview.sh",
        "#!/bin/sh\n"
        "dir=\"$(dirname \"$0\")\"\n"
        "read config\n"
        "printf '%s\\n' \"$config\" >> \"$dir/configs.txt\"\n"
        "case \"$config\" in\n"
        "*'\"user_agent\"'*) echo '{\"event\":\"user_agent\",\"value\":\"TestUA/1.0\"}' ;;\n"
        "*'\"cookies\"'*)\n"
        "    [ -f \"$dir/events.txt\" ] && cat \"$dir/events.txt\"\n"
        "    [ -f \"$dir/hold\" ] && sleep 5\n"
        "    ;;\n"
        "esac\n"
        "exit 0\n");
    chmod(plat_path_cstr(f->webview), 0755);
    f->app->webview_exe = plat_path_cstr(f->webview);
    // Never the real port or desktop notifications
    f->app->rpc_port = 0;
    f->app->notify_bus = "";
}

static void fixture_free(fixture_t* f) {
    app_free(f->app);
    http_server_free(&f->http);
    m_string_clear(f->host);
    plat_path_free(f->webview);
    plat_path_free(f->configs);
    test_temp_dir_free(f->dir);
}

static void fixture_cookie(fixture_t* f, const char* name, const char* value) {
    m_string_t key;
    m_string_t val;
    m_string_init_set_cstr(key, name);
    m_string_init_set_cstr(val, value);
    cookie_dict_set_at(f->app->cookies, key, val);
    m_string_clear(key);
    m_string_clear(val);
}

static const char* fixture_cookie_get(fixture_t* f, const char* name) {
    m_string_t key;
    m_string_init_set_cstr(key, name);
    const m_string_t* value = cookie_dict_get(f->app->cookies, key);
    m_string_clear(key);
    return value != NULL ? m_string_get_cstr(*value) : NULL;
}

static void fixture_configs(fixture_t* f, m_string_ptr out) {
    m_string_reset(out);
    if(plat_path_is_file(f->configs)) plat_path_read_text(f->configs, out);
}

static size_t count_lines(const m_string_t text) {
    size_t count = 0;
    for(const char* c = m_string_get_cstr(text); *c != '\0'; c++) {
        if(*c == '\n') count++;
    }
    return count;
}

static void fixture_heads(fixture_t* f, m_string_ptr out) {
    plat_mutex_acquire(f->http.mutex, PLAT_TIMEOUT_FOREVER);
    m_string_set(out, f->http.heads);
    plat_mutex_release(f->http.mutex);
}

static int32_t fixture_served(fixture_t* f) {
    plat_mutex_acquire(f->http.mutex, PLAT_TIMEOUT_FOREVER);
    const int32_t served = f->server.served;
    plat_mutex_release(f->http.mutex);
    return served;
}

// Hands back results and ticks the app until the condition holds, false if it takes too long
#define WAIT_FOR(app, cond)                              \
    ({                                                   \
        bool _done = false;                              \
        for(int32_t _i = 0; _i < 2000 && !_done; _i++) { \
            plat_run_tick();                             \
            _done = (cond);                              \
            if(!_done) {                                 \
                app_tick(app);                           \
                plat_time_sleep_ms(5);                   \
            }                                            \
        }                                                \
        _done;                                           \
    })

static void result_done(app_t* app, void* ctx, net_response_t* response) {
    UNUSED(app);
    result_t* result = ctx;
    result->done = true;
    result->error = response->error;
    result->status = response->status;
    const size_t size = m_bstring_size(response->body);
    m_string_reset(result->body);
    if(size > 0) {
        m_string_set_cstrn(
            result->body,
            (const char*)m_bstring_view(response->body, 0, size),
            size);
    }
}

static void result_init(result_t* result) {
    *result = (result_t){};
    m_string_init(result->body);
}

static void fixture_get(fixture_t* f, const char* path, bool refresh, result_t* result) {
    m_string_t url;
    m_string_init_printf(url, "%s%s", m_string_get_cstr(f->host), path);
    app_f95zone_request(
        f->app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .refresh = refresh,
            .done = result_done,
            .ctx = result,
        });
    m_string_clear(url);
}

static void login_done(app_t* app, void* ctx, app_f95zone_login_t result) {
    UNUSED(app);
    login_result_t* login = ctx;
    login->done = true;
    login->result = result;
}

// The forum sees the integrated browser's user agent, asked once, and a request a second like
// Python, the /sam/ endpoints don't
TEST(user_agent) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    app_f95zone_set_waits(f.app, 5000, 120000, 1000);
    fixture_cookie(&f, "xf_user", "1,abc");
    result_t sam;
    result_t first;
    result_t second;
    result_init(&sam);
    result_init(&first);
    result_init(&second);
    m_string_t heads_sam;
    m_string_t heads;
    m_string_t configs;
    m_string_init(heads_sam);
    m_string_init(heads);
    m_string_init(configs);

    fixture_get(&f, "/sam/latest_alpha/", false, &sam);
    const bool sam_done = WAIT_FOR(f.app, sam.done);
    fixture_heads(&f, heads_sam);
    fixture_configs(&f, configs);
    const bool sam_no_webview = m_string_empty_p(configs);
    const plat_time_ms_t start = plat_time_get_mono_ms();
    fixture_get(&f, "/threads/1/", false, &first);
    fixture_get(&f, "/threads/2/", false, &second);
    // Queued for the forum's limit, which the status text shows like Python
    const bool queued = WAIT_FOR(f.app, app_f95zone_ratelimited(f.app));
    const bool done = WAIT_FOR(f.app, first.done && second.done);
    const plat_time_ms_t took = plat_time_get_mono_ms() - start;
    fixture_heads(&f, heads);
    fixture_configs(&f, configs);

    CHECK(sam_done);
    CHECK(sam_no_webview);
    CHECK(strstr(m_string_get_cstr(heads_sam), "TestUA") == NULL);
    CHECK(strstr(m_string_get_cstr(heads_sam), "xf_user=1,abc") != NULL);
    CHECK(queued);
    CHECK(!app_f95zone_ratelimited(f.app));
    CHECK(done);
    CHECK(took >= 900);
    CHECK_INT(first.status, 200);
    CHECK_STR(m_string_get_cstr(first.body), "ok");
    CHECK(strstr(m_string_get_cstr(heads), "User-Agent: TestUA/1.0\r\n") != NULL);
    CHECK(strstr(m_string_get_cstr(heads), "Cookie: xf_user=1,abc\r\n") != NULL);
    CHECK_INT(count_lines(configs), 1);
    CHECK(strstr(m_string_get_cstr(configs), "\"private\":true") != NULL);

    m_string_clear(heads_sam);
    m_string_clear(heads);
    m_string_clear(configs);
    m_string_clear(sam.body);
    m_string_clear(first.body);
    m_string_clear(second.body);
    fixture_free(&f);
}

// Without the integrated browser, the forum is still requested with the default user agent
TEST(user_agent_missing) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    f.app->webview_exe = "/nonexistent/F95Checker-webview";
    result_t result;
    result_init(&result);
    fixture_get(&f, "/threads/1/", false, &result);
    const bool done = WAIT_FOR(f.app, result.done);
    const bool no_error = msgbox_ptr_list_empty_p(f.app->msgboxes);
    m_string_clear(result.body);
    fixture_free(&f);
    CHECK(done);
    CHECK(no_error);
    CHECK_INT(result.status, 200);
}

// Retried with 5 seconds more each time like Python, which the status text shows
TEST(ratelimit) {
    fixture_t f;
    fixture_init(&f, SERVER_RATELIMIT, 2);
    app_f95zone_set_waits(f.app, 20, 120000, 0);
    result_t result;
    result_init(&result);
    fixture_get(&f, "/sam/latest_alpha/", false, &result);
    const bool sleeping = WAIT_FOR(f.app, app_f95zone_ratelimited(f.app));
    m_string_t status;
    m_string_init(status);
    app_status_text(f.app, status);
    const bool status_text = m_string_equal_cstr_p(status, "Waiting for F95zone ratelimit...");
    m_string_clear(status);
    const bool done = WAIT_FOR(f.app, result.done);
    const bool awake = !app_f95zone_ratelimited(f.app);
    const int32_t served = fixture_served(&f);
    CHECK(sleeping);
    CHECK(status_text);
    CHECK(done);
    CHECK(awake);
    CHECK_INT(served, 3);
    CHECK_INT(result.status, 200);
    m_string_clear(result.body);
    fixture_free(&f);
}

// Ratelimit pages that don't say 429 count too, and it gives up after 10 tries like Python
TEST(ratelimit_gives_up) {
    fixture_t f;
    fixture_init(&f, SERVER_RATELIMIT_PAGE, 100);
    app_f95zone_set_waits(f.app, 1, 120000, 0);
    result_t result;
    result_init(&result);
    fixture_get(&f, "/sam/latest_alpha/", false, &result);
    const bool done = WAIT_FOR(f.app, result.done);
    const int32_t served = fixture_served(&f);
    CHECK(done);
    CHECK_INT(served, 10);
    CHECK_STR(m_string_get_cstr(result.body), RATELIMIT_PAGE);
    CHECK(!app_f95zone_ratelimited(f.app));
    m_string_clear(result.body);
    fixture_free(&f);
}

// Requests that hit a captcha share one prompt, solving it saves the cookies and retries them
TEST(captcha_solve) {
    fixture_t f;
    fixture_init(&f, SERVER_CAPTCHA, 2);
    fixture_cookie(&f, "xf_user", "1,abc");
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"cf_clearance\",\"value\":\"solved\"}\n"
        "{\"event\":\"title_found\"}\n");
    result_t first;
    result_t second;
    result_init(&first);
    result_init(&second);
    m_string_t configs;
    m_string_init(configs);

    fixture_get(&f, "/threads/1/", false, &first);
    fixture_get(&f, "/threads/2/", false, &second);
    const bool both_held = WAIT_FOR(f.app, fixture_served(&f) == 2) &&
                           WAIT_FOR(f.app, app_f95zone_captcha_prompt(f.app) != 0);
    plat_time_sleep_ms(50);
    plat_run_tick();
    const uint32_t prompt = app_f95zone_captcha_prompt(f.app);
    const bool waiting = !first.done && !second.done;
    // A stale prompt does nothing
    app_f95zone_captcha_answer(f.app, prompt + 1, false);
    const bool still_prompt = app_f95zone_captcha_prompt(f.app) == prompt;
    app_f95zone_captcha_answer(f.app, prompt, true);
    const bool prompt_gone = app_f95zone_captcha_prompt(f.app) == 0;
    const bool done = WAIT_FOR(f.app, first.done && second.done);
    fixture_configs(&f, configs);
    const char* clearance = fixture_cookie_get(&f, "cf_clearance");
    const char* user = fixture_cookie_get(&f, "xf_user");

    CHECK(both_held);
    CHECK(prompt != 0);
    CHECK(waiting);
    CHECK(still_prompt);
    CHECK(prompt_gone);
    CHECK(done);
    CHECK_STR(m_string_get_cstr(first.body), "ok");
    CHECK_STR(m_string_get_cstr(second.body), "ok");
    CHECK_INT(fixture_served(&f), 4);
    CHECK_STR(clearance, "solved");
    CHECK_STR(user, "1,abc");
    CHECK(strstr(m_string_get_cstr(configs), "F95Checker: Solve Cloudflare Captcha") != NULL);
    CHECK(strstr(m_string_get_cstr(configs), "\"title_search\":\"F95zone\"") != NULL);
    CHECK(strstr(m_string_get_cstr(configs), "\"xf_user\":\"1,abc\"") != NULL);

    m_string_clear(configs);
    m_string_clear(first.body);
    m_string_clear(second.body);
    fixture_free(&f);
}

// Closing the window without solving it gives back the captcha page for the caller to report
TEST(captcha_unsolved) {
    fixture_t f;
    fixture_init(&f, SERVER_CAPTCHA, 1);
    result_t result;
    result_init(&result);
    fixture_get(&f, "/threads/1/", false, &result);
    const bool prompted = WAIT_FOR(f.app, app_f95zone_captcha_prompt(f.app) != 0);
    app_f95zone_captcha_answer(f.app, app_f95zone_captcha_prompt(f.app), true);
    const bool done = WAIT_FOR(f.app, result.done);
    CHECK(prompted);
    CHECK(done);
    CHECK_INT(result.status, 403);
    CHECK_STR(m_string_get_cstr(result.body), CAPTCHA_PAGE);
    CHECK_INT(fixture_served(&f), 1);
    m_string_clear(result.body);
    fixture_free(&f);
}

TEST(captcha_cancel) {
    fixture_t f;
    fixture_init(&f, SERVER_CAPTCHA, 1);
    result_t result;
    result_init(&result);
    fixture_get(&f, "/threads/1/", false, &result);
    const bool prompted = WAIT_FOR(f.app, app_f95zone_captcha_prompt(f.app) != 0);
    app_f95zone_captcha_answer(f.app, app_f95zone_captcha_prompt(f.app), false);
    const bool done = WAIT_FOR(f.app, result.done);
    m_string_t configs;
    m_string_init(configs);
    fixture_configs(&f, configs);
    CHECK(prompted);
    CHECK(done);
    CHECK_STR(m_string_get_cstr(result.body), CAPTCHA_PAGE);
    CHECK(strstr(m_string_get_cstr(configs), "Captcha") == NULL);
    m_string_clear(configs);
    m_string_clear(result.body);
    fixture_free(&f);
}

// Unanswered prompts and unsolved windows expire, the window is closed without saving cookies
TEST(captcha_timeout) {
    fixture_t f;
    fixture_init(&f, SERVER_CAPTCHA, 2);
    app_f95zone_set_waits(f.app, 5000, 100, 0);
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"cf_clearance\",\"value\":\"partial\"}\n");
    fixture_write(&f, "hold", "");
    result_t first;
    result_t second;
    result_init(&first);
    result_init(&second);

    fixture_get(&f, "/threads/1/", false, &first);
    const bool prompt_expired = WAIT_FOR(f.app, first.done);
    fixture_get(&f, "/threads/2/", false, &second);
    const bool prompted = WAIT_FOR(f.app, app_f95zone_captcha_prompt(f.app) != 0);
    app_f95zone_captcha_answer(f.app, app_f95zone_captcha_prompt(f.app), true);
    const bool window_expired = WAIT_FOR(f.app, second.done);
    const bool closed = WAIT_FOR(f.app, app_webview_array_empty_p(f.app->webviews));
    const char* clearance = fixture_cookie_get(&f, "cf_clearance");

    CHECK(prompt_expired);
    CHECK_STR(m_string_get_cstr(first.body), CAPTCHA_PAGE);
    CHECK(prompted);
    CHECK(window_expired);
    CHECK_STR(m_string_get_cstr(second.body), CAPTCHA_PAGE);
    CHECK(closed);
    CHECK(clearance == NULL);
    CHECK_INT(app_f95zone_captcha_prompt(f.app), 0);
    m_string_clear(first.body);
    m_string_clear(second.body);
    fixture_free(&f);
}

// Like Python, no prompt while in background mode and /sam/ pages never get one
TEST(captcha_no_prompt) {
    fixture_t f;
    fixture_init(&f, SERVER_CAPTCHA, 2);
    f.app->window_hidden = true;
    result_t hidden;
    result_t sam;
    result_init(&hidden);
    result_init(&sam);
    fixture_get(&f, "/threads/1/", false, &hidden);
    const bool hidden_done = WAIT_FOR(f.app, hidden.done);
    f.app->window_hidden = false;
    fixture_get(&f, "/sam/latest_alpha/", false, &sam);
    const bool sam_done = WAIT_FOR(f.app, sam.done);
    CHECK(hidden_done);
    CHECK(sam_done);
    CHECK_STR(m_string_get_cstr(hidden.body), CAPTCHA_PAGE);
    CHECK_STR(m_string_get_cstr(sam.body), CAPTCHA_PAGE);
    CHECK_INT(app_f95zone_captcha_prompt(f.app), 0);
    m_string_clear(hidden.body);
    m_string_clear(sam.body);
    fixture_free(&f);
}

// Done once xf_user changes, the window is closed and the cookies saved
TEST(login) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    fixture_cookie(&f, "xf_user", "old");
    fixture_cookie(&f, "other", "kept");
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"old\"}\n"
        "{\"event\":\"cookie\",\"name\":\"xf_session\",\"value\":\"s\"}\n"
        "{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"new\"}\n");
    fixture_write(&f, "hold", "");
    login_result_t first = {};
    login_result_t second = {};
    m_string_t configs;
    m_string_init(configs);

    app_f95zone_login(f.app, false, login_done, &first);
    app_f95zone_login(f.app, false, login_done, &second);
    const plat_time_ms_t start = plat_time_get_mono_ms();
    const bool done = WAIT_FOR(f.app, first.done && second.done);
    const plat_time_ms_t took = plat_time_get_mono_ms() - start;
    const bool closed = WAIT_FOR(f.app, app_webview_array_empty_p(f.app->webviews));
    fixture_configs(&f, configs);
    const char* user = fixture_cookie_get(&f, "xf_user");
    const char* session = fixture_cookie_get(&f, "xf_session");
    const char* other = fixture_cookie_get(&f, "other");

    CHECK(done);
    CHECK(took < 3000);
    CHECK(closed);
    CHECK_INT(first.result, APP_F95ZONE_LOGIN_OK);
    CHECK_INT(second.result, APP_F95ZONE_LOGIN_OK);
    CHECK_INT(count_lines(configs), 1);
    CHECK(strstr(m_string_get_cstr(configs), "F95Checker: Login to F95zone") != NULL);
    CHECK(strstr(m_string_get_cstr(configs), "/login/") != NULL);
    CHECK_STR(user, "new");
    CHECK_STR(session, "s");
    CHECK_STR(other, "kept");

    m_string_clear(configs);
    fixture_free(&f);
}

// Closing the window isn't an error, the cookies are still saved like Python
TEST(login_closed) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    fixture_cookie(&f, "xf_user", "old");
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"old\"}\n"
        "{\"event\":\"cookie\",\"name\":\"xf_csrf\",\"value\":\"c\"}\n");
    login_result_t login = {};
    app_f95zone_login(f.app, false, login_done, &login);
    const bool done = WAIT_FOR(f.app, login.done);
    const char* csrf = fixture_cookie_get(&f, "xf_csrf");
    const bool no_error = msgbox_ptr_list_empty_p(f.app->msgboxes);
    CHECK(done);
    CHECK_INT(login.result, APP_F95ZONE_LOGIN_FAILED);
    CHECK_STR(csrf, "c");
    CHECK(no_error);
    fixture_free(&f);
}

TEST(login_missing) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    f.app->webview_exe = "/nonexistent/F95Checker-webview";
    login_result_t login = {};
    app_f95zone_login(f.app, false, login_done, &login);
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    const bool title = msgbox != NULL &&
                       m_string_equal_cstr_p(msgbox->title, "Login window failure");
    if(msgbox != NULL) msgbox_free(msgbox);
    fixture_free(&f);
    CHECK(login.done);
    CHECK_INT(login.result, APP_F95ZONE_LOGIN_ERROR);
    CHECK(title);
}

// Python's assert_login(): checks the latest updates page, logs in and checks again
TEST(assert_login) {
    fixture_t f;
    fixture_init(&f, SERVER_LOGGED_OUT, 1);
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"new\"}\n");
    fixture_write(&f, "hold", "");
    login_result_t logged_out = {};
    login_result_t logged_in = {};
    m_string_t configs;
    m_string_init(configs);

    app_f95zone_assert_login(f.app, false, login_done, &logged_out);
    const bool first_done = WAIT_FOR(f.app, logged_out.done);
    fixture_configs(&f, configs);
    const bool logged_in_window = strstr(m_string_get_cstr(configs), "Login") != NULL;
    unlink(plat_path_cstr(f.configs));
    app_f95zone_assert_login(f.app, false, login_done, &logged_in);
    const bool second_done = WAIT_FOR(f.app, logged_in.done);
    fixture_configs(&f, configs);
    const char* path = m_string_get_cstr(f.http.requests);

    CHECK(first_done);
    CHECK_INT(logged_out.result, APP_F95ZONE_LOGIN_OK);
    CHECK(logged_in_window);
    CHECK(second_done);
    CHECK_INT(logged_in.result, APP_F95ZONE_LOGIN_OK);
    CHECK(m_string_empty_p(configs));
    CHECK_STR(path, "/sam/latest_alpha/\n/sam/latest_alpha/\n/sam/latest_alpha/\n");

    m_string_clear(configs);
    fixture_free(&f);
}

// Still logged out after the window means the login failed
TEST(assert_login_failed) {
    fixture_t f;
    fixture_init(&f, SERVER_LOGGED_OUT, 2);
    login_result_t login = {};
    app_f95zone_assert_login(f.app, false, login_done, &login);
    const bool done = WAIT_FOR(f.app, login.done);
    CHECK(done);
    CHECK_INT(login.result, APP_F95ZONE_LOGIN_FAILED);
    fixture_free(&f);
}

// Cancelling a refresh also stops its F95zone requests, even while they wait
TEST(refresh_cancel) {
    fixture_t f;
    fixture_init(&f, SERVER_RATELIMIT, 100);
    result_t refresh;
    result_t other;
    result_init(&refresh);
    result_init(&other);
    fixture_get(&f, "/sam/1/", true, &refresh);
    fixture_get(&f, "/sam/2/", false, &other);
    const bool sleeping = WAIT_FOR(
        f.app,
        fixture_served(&f) == 2 && app_f95zone_ratelimited(f.app));
    app_refresh_cancel(f.app);
    const bool cancelled = WAIT_FOR(f.app, refresh.done);
    const bool other_waiting = !other.done;
    fixture_free(&f);
    CHECK(sleeping);
    CHECK(cancelled);
    CHECK_INT(refresh.error, NET_ERROR_CANCELLED);
    CHECK(other_waiting);
    // Given back when the app is freed
    CHECK(other.done);
    CHECK_INT(other.error, NET_ERROR_CANCELLED);
    m_string_clear(refresh.body);
    m_string_clear(other.body);
}

// Requests waiting for the captcha answer are given back when the app quits
TEST(free_captcha) {
    fixture_t f;
    fixture_init(&f, SERVER_CAPTCHA, 1);
    result_t result;
    result_init(&result);
    fixture_get(&f, "/threads/1/", false, &result);
    const bool prompted = WAIT_FOR(f.app, app_f95zone_captcha_prompt(f.app) != 0);
    fixture_free(&f);
    CHECK(prompted);
    CHECK(result.done);
    CHECK_INT(result.error, NET_ERROR_CANCELLED);
    m_string_clear(result.body);
}

#define NOTIFS_NONE "{\"visitor\":{\"alerts_unviewed\":\"0\",\"conversations_unread\":\"0\"}}"
#define NOTIFS_UNREAD \
    "{\"visitor\":{\"alerts_unviewed\":\"1,002\",\"conversations_unread\":\"3\"}}"
#define NOTIFS_GUEST "{\"status\":\"ok\"}"

static void fixture_notifs(fixture_t* f, const char* const* notifs, size_t count) {
    plat_mutex_acquire(f->http.mutex, PLAT_TIMEOUT_FOREVER);
    f->server.notifs = notifs;
    f->server.notifs_count = count;
    plat_mutex_release(f->http.mutex);
}

// Python's check_notifs() on its own: counted as a refresh of one item, without the library
TEST(notifs_check) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const notifs[] = {NOTIFS_UNREAD};
    fixture_notifs(&f, notifs, ARRAY_LEN(notifs));
    const uint32_t generation = f.app->refresh.notifs_generation;
    const bool started = app_notifs_check(f.app);
    const bool busy = !app_notifs_check(f.app) && !app_refresh(f.app, NULL, 0, 0);
    const size_t total = f.app->refresh.total;
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);
    const app_refresh_t* refresh = &f.app->refresh;

    CHECK(started);
    CHECK(busy);
    CHECK_INT(total, 1);
    CHECK(done);
    CHECK(!refresh->failed);
    CHECK_INT(refresh->progress, 1);
    CHECK_INT(refresh->notifs_generation, generation + 1);
    CHECK_INT(refresh->notifs_alerts, 1002);
    CHECK_INT(refresh->notifs_inbox, 3);
    CHECK_INT(f.app->settings->last_successful_refresh, 0);
    CHECK(msgbox_ptr_list_empty_p(f.app->msgboxes));
    CHECK_STR(m_string_get_cstr(f.http.requests), "/direct-messages/popup?_xfResponseType=json\n");
    fixture_free(&f);
}

// After the games when the settings want it, before the refresh counts as successful
TEST(notifs_after_refresh) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const notifs[] = {NOTIFS_NONE};
    fixture_notifs(&f, notifs, ARRAY_LEN(notifs));
    const uint32_t generation = f.app->refresh.notifs_generation;

    app_refresh(f.app, NULL, 0, 0);
    const bool skipped_done = WAIT_FOR(f.app, !f.app->refresh.active);
    const int32_t skipped_requests = fixture_served(&f);

    f.app->settings->check_notifs = true;
    app_refresh(f.app, NULL, 0, APP_REFRESH_NO_NOTIFS);
    const bool no_notifs_done = WAIT_FOR(f.app, !f.app->refresh.active);
    const int32_t no_notifs_requests = fixture_served(&f);

    f.app->settings->last_successful_refresh = 0;
    app_refresh(f.app, NULL, 0, 0);
    const size_t total = f.app->refresh.total;
    const bool waiting = f.app->refresh.active;
    const bool not_yet = f.app->settings->last_successful_refresh == 0;
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);

    CHECK(skipped_done);
    CHECK_INT(skipped_requests, 0);
    CHECK(no_notifs_done);
    CHECK_INT(no_notifs_requests, 0);
    CHECK_INT(total, 1);
    CHECK(waiting);
    CHECK(not_yet);
    CHECK(done);
    CHECK_INT(fixture_served(&f), 1);
    CHECK_INT(f.app->refresh.progress, 1);
    // Bumped even without any, so the last popup is replaced
    CHECK_INT(f.app->refresh.notifs_generation, generation + 1);
    CHECK(f.app->settings->last_successful_refresh != 0);
    fixture_free(&f);
}

// Logged out, it logs in and checks again like Python
TEST(notifs_login) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const notifs[] = {NOTIFS_GUEST, NOTIFS_UNREAD};
    fixture_notifs(&f, notifs, ARRAY_LEN(notifs));
    f.server.logged_out = 1;
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"new\"}\n");
    fixture_write(&f, "hold", "");
    app_notifs_check(f.app);
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);
    CHECK(done);
    CHECK(!f.app->refresh.failed);
    CHECK_INT(f.app->refresh.notifs_alerts, 1002);
    CHECK_STR(fixture_cookie_get(&f, "xf_user"), "new");
    CHECK_STR(
        m_string_get_cstr(f.http.requests),
        "/direct-messages/popup?_xfResponseType=json\n/sam/latest_alpha/\n/sam/latest_alpha/\n"
        "/direct-messages/popup?_xfResponseType=json\n");
    fixture_free(&f);
}

// Closing the login window skips it quietly and the refresh still succeeds, like Python
TEST(notifs_login_closed) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const notifs[] = {NOTIFS_GUEST};
    fixture_notifs(&f, notifs, ARRAY_LEN(notifs));
    f.server.logged_out = 2;
    f.app->settings->check_notifs = true;
    const uint32_t generation = f.app->refresh.notifs_generation;
    app_refresh(f.app, NULL, 0, 0);
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);
    CHECK(done);
    CHECK(!f.app->refresh.failed);
    CHECK(msgbox_ptr_list_empty_p(f.app->msgboxes));
    CHECK_INT(f.app->refresh.notifs_generation, generation);
    CHECK(f.app->settings->last_successful_refresh != 0);
    fixture_free(&f);
}

// Still no visitor after logging in, or a response that can't be read, fails the refresh
TEST(notifs_errors) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const guest[] = {NOTIFS_GUEST};
    fixture_notifs(&f, guest, ARRAY_LEN(guest));
    f.app->settings->check_notifs = true;
    app_refresh(f.app, NULL, 0, 0);
    const bool unknown_done = WAIT_FOR(f.app, !f.app->refresh.active);
    const bool unknown_failed = f.app->refresh.failed;
    msgbox_t* unknown = app_msgbox_pop(f.app);

    static const char* const broken[] = {"{\"visitor\": {"};
    fixture_notifs(&f, broken, ARRAY_LEN(broken));
    app_notifs_check(f.app);
    const bool broken_done = WAIT_FOR(f.app, !f.app->refresh.active);
    msgbox_t* invalid = app_msgbox_pop(f.app);

    CHECK(unknown_done);
    CHECK(unknown_failed);
    CHECK(unknown != NULL);
    if(unknown != NULL) {
        CHECK_STR(m_string_get_cstr(unknown->title), "Notifs check error");
        CHECK_STR(
            m_string_get_cstr(unknown->message),
            "The F95zone notification endpoint returned an unknown response");
        CHECK(strstr(m_string_get_cstr(unknown->more), "\"status\"") != NULL);
        msgbox_free(unknown);
    }
    CHECK_INT(f.app->settings->last_successful_refresh, 0);
    CHECK(broken_done);
    CHECK(f.app->refresh.failed);
    CHECK(invalid != NULL);
    if(invalid != NULL) {
        CHECK_STR(m_string_get_cstr(invalid->title), "Notifs check error");
        CHECK(strstr(m_string_get_cstr(invalid->more), "Response body:\n{\"visitor\": {") != NULL);
        msgbox_free(invalid);
    }
    fixture_free(&f);
}

TEST(notifs_cancel) {
    fixture_t f;
    fixture_init(&f, SERVER_RATELIMIT, 100);
    app_notifs_check(f.app);
    const bool sleeping = WAIT_FOR(f.app, app_f95zone_ratelimited(f.app));
    app_refresh_cancel(f.app);
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);
    CHECK(sleeping);
    CHECK(done);
    CHECK(f.app->refresh.failed);
    CHECK(msgbox_ptr_list_empty_p(f.app->msgboxes));
    fixture_free(&f);
}

// Python's download_webpage(): saved with links to the site and opened from a temp file, which is
// removed at exit
TEST(browser_html) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    f.server.page = "<html><body><a href=\"/threads/2/\">Next</a><img src=\"//cdn/x.png\"></body>"
                    "</html>";
    const char* old_tmp = getenv("TMPDIR");
    char* saved_tmp = old_tmp != NULL ? strdup(old_tmp) : NULL;
    setenv("TMPDIR", plat_path_cstr(f.dir), 1);
    f.app->settings->browser_html = true;
    m_string_t url;
    m_string_t configs;
    m_string_t page;
    m_string_init_printf(url, "%s/threads/1/", m_string_get_cstr(f.host));
    m_string_init(configs);
    m_string_init(page);

    app_open_webpage(f.app, m_string_get_cstr(url));
    const bool opened = WAIT_FOR(
        f.app,
        (fixture_configs(&f, configs), strstr(m_string_get_cstr(configs), "\"open\"") != NULL));
    // The last one, after the user agent
    const char* last = strstr(m_string_get_cstr(configs), "{\"action\":\"open\"");
    json_object* json = json_tokener_parse(last != NULL ? last : "null");
    const char* file_url = json_object_get_string(json_object_object_get(json, "url"));
    const bool is_temp = file_url != NULL && strncmp(file_url, "file://", 7) == 0 &&
                         strstr(file_url, "/F95Checker-Temp-") != NULL &&
                         strstr(file_url, ".html") != NULL;
    plat_path_t* file = plat_path_init(is_temp ? file_url + 7 : "/nonexistent");
    const bool read = plat_path_read_text(file, page);
    m_string_t link;
    m_string_init_printf(link, "href=\"%s/threads/2/\"", m_string_get_cstr(f.host));
    const bool absolute = strstr(m_string_get_cstr(page), m_string_get_cstr(link)) != NULL &&
                          strstr(m_string_get_cstr(page), "src=\"https://cdn/x.png\"") != NULL;
    const char* requests = m_string_get_cstr(f.http.requests);
    const bool requested = strcmp(requests, "/sam/latest_alpha/\n/threads/1/\n") == 0;

    fixture_free(&f);
    const bool removed = !plat_path_is_file(file);
    if(saved_tmp != NULL) {
        setenv("TMPDIR", saved_tmp, 1);
        free(saved_tmp);
    } else {
        unsetenv("TMPDIR");
    }
    plat_path_free(file);
    json_object_put(json);
    m_string_clear(link);
    m_string_clear(url);
    m_string_clear(configs);
    m_string_clear(page);

    CHECK(opened);
    CHECK(is_temp);
    CHECK(read);
    CHECK(absolute);
    CHECK(requested);
    CHECK(removed);
}

// Other sites open as they are, and nothing opens when not logged in
TEST(browser_html_skipped) {
    fixture_t f;
    fixture_init(&f, SERVER_LOGGED_OUT, 2);
    f.app->settings->browser_html = true;
    m_string_t configs;
    m_string_init(configs);
    m_string_t url;
    m_string_init_printf(url, "%s/threads/1/", m_string_get_cstr(f.host));

    app_open_webpage(f.app, "https://example.com/threads/1/");
    const bool other = WAIT_FOR(
        f.app,
        (fixture_configs(&f, configs),
         strstr(m_string_get_cstr(configs), "\"open\"") != NULL &&
             strstr(m_string_get_cstr(configs), "example.com") != NULL));
    const int32_t other_requests = fixture_served(&f);
    unlink(plat_path_cstr(f.configs));

    app_open_webpage(f.app, m_string_get_cstr(url));
    const bool checked = WAIT_FOR(f.app, fixture_served(&f) == 2);
    // The login window closes without logging in, then it's checked again
    const bool rechecked = WAIT_FOR(f.app, app_webview_array_empty_p(f.app->webviews));
    plat_time_sleep_ms(100);
    plat_run_tick();
    fixture_configs(&f, configs);
    const bool not_opened = strstr(m_string_get_cstr(configs), "\"open\"") == NULL;

    m_string_clear(url);
    m_string_clear(configs);
    fixture_free(&f);
    CHECK(other);
    CHECK_INT(other_requests, 0);
    CHECK(checked);
    CHECK(rechecked);
    CHECK(not_opened);
}

#define LIST_NEW_ROW(href)                                                                     \
    "<div class=\"f95wg-row\"><div class=\"f95wg-row-title\"><a href=\"" href "\">T</a></div>" \
    "</div>"
#define LIST_PAGE(rows) "<div class=\"p-body-pageContent\">" rows "</div>"

static void fixture_lists(fixture_t* f, const char* const* lists, size_t count) {
    plat_mutex_acquire(f->http.mutex, PLAT_TIMEOUT_FOREVER);
    f->server.lists = lists;
    f->server.lists_count = count;
    plat_mutex_release(f->http.mutex);
}

// Python's import_f95_watched(): every page of each tab, then added with a summary
TEST(import_watched) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const lists[] = {
        "/watched/threads?tab=new&src=watched&hide_seen=0&page=1",
        LIST_PAGE(LIST_NEW_ROW("/threads/a.1/")),
        "/watched/threads?tab=new&src=watched&hide_seen=0&page=2",
        LIST_PAGE(LIST_NEW_ROW("/threads/b.2/")),
        "/watched/threads?tab=games&unread=0&page=1",
        LIST_PAGE(
            "<div class=\"structItemContainer\"><div class=\"structItem-title\" "
            "uix-href=\"/threads/c.3/\"></div></div>"),
        "/watched/threads?tab=other&unread=0&page=1",
        LIST_PAGE(
            "<div class=\"structItemContainer\"><div class=\"structItem-title\" "
            "uix-href=\"/threads/1/\"></div></div>"),
    };
    fixture_lists(&f, lists, ARRAY_LEN(lists));
    const bool started = app_import_f95zone(f.app, false);
    const bool busy = !app_import_f95zone(f.app, true);
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);
    m_string_t ids;
    m_string_init(ids);
    bool force_summary = false;
    const size_t imports = app_import_list_size(f.app->imports);
    if(imports == 1) {
        const app_import_t* import = app_import_list_front(f.app->imports);
        force_summary = (*import)->force_summary;
        for each(f95zone_thread_match_t*, thread, f95zone_thread_match_array_t, (*import)->threads) {
            m_string_cat_printf(ids, "%d,", (*thread)->id);
        }
    }

    CHECK(started);
    CHECK(busy);
    CHECK(done);
    CHECK(!f.app->refresh.failed);
    CHECK(msgbox_ptr_list_empty_p(f.app->msgboxes));
    CHECK_INT(imports, 1);
    CHECK(force_summary);
    // Duplicates are left to adding them, like Python
    CHECK_STR(m_string_get_cstr(ids), "1,2,3,1,");
    CHECK_INT(f.app->refresh.progress, 8);
    CHECK_INT(f.app->refresh.total, 8);
    CHECK_STR(
        m_string_get_cstr(f.http.requests),
        "/sam/latest_alpha/\n"
        "/watched/threads?tab=new&src=watched&hide_seen=0&page=1\n"
        "/watched/threads?tab=new&src=watched&hide_seen=0&page=2\n"
        "/watched/threads?tab=new&src=watched&hide_seen=0&page=3\n"
        "/watched/threads?tab=games&unread=0&page=1\n"
        "/watched/threads?tab=games&unread=0&page=2\n"
        "/watched/threads?tab=other&unread=0&page=1\n"
        "/watched/threads?tab=other&unread=0&page=2\n");
    m_string_clear(ids);
    fixture_free(&f);
}

TEST(import_bookmarks) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const lists[] = {
        "/watched/threads?tab=bookmarks&page=1",
        LIST_PAGE(
            "<ol class=\"listPlain\"><li><div class=\"contentRow-title\">"
            "<a href=\"/threads/x.5/post-6\">P</a></div></li></ol>"),
    };
    fixture_lists(&f, lists, ARRAY_LEN(lists));
    app_import_f95zone(f.app, true);
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);
    const size_t imports = app_import_list_size(f.app->imports);
    CHECK(done);
    CHECK_INT(imports, 1);
    CHECK_STR(
        m_string_get_cstr(f.http.requests),
        "/sam/latest_alpha/\n"
        "/watched/threads?tab=new&src=bookmarked&hide_seen=0&page=1\n"
        "/watched/threads?tab=bookmarks&page=1\n"
        "/watched/threads?tab=bookmarks&page=2\n");
    fixture_free(&f);
}

TEST(import_empty) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    app_import_f95zone(f.app, true);
    const bool done = WAIT_FOR(f.app, !f.app->refresh.active);
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    CHECK(done);
    CHECK(!f.app->refresh.failed);
    CHECK(app_import_list_empty_p(f.app->imports));
    CHECK(msgbox != NULL);
    if(msgbox != NULL) {
        CHECK_STR(m_string_get_cstr(msgbox->title), "No threads");
        CHECK_STR(
            m_string_get_cstr(msgbox->message),
            "Your F95zone bookmark list contains no valid threads to import!");
        msgbox_free(msgbox);
    }
    fixture_free(&f);
}

// Stops at the first error page, and quietly when not logged in, like Python
TEST(import_errors) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const lists[] = {
        "/watched/threads?tab=new&src=watched&hide_seen=0&page=1",
        "<body data-template=\"error\"><div class=\"p-body-pageContent\"><div "
        "class=\"blockMessage\">Oops</div></div></body>",
    };
    fixture_lists(&f, lists, ARRAY_LEN(lists));
    app_import_f95zone(f.app, false);
    const bool error_done = WAIT_FOR(f.app, !f.app->refresh.active);
    const bool error_failed = f.app->refresh.failed;
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    const int32_t error_served = fixture_served(&f);

    f.server.logged_out = 2;
    app_import_f95zone(f.app, false);
    const bool login_done = WAIT_FOR(f.app, !f.app->refresh.active);
    const int32_t login_served = fixture_served(&f) - error_served;

    CHECK(error_done);
    CHECK(error_failed);
    CHECK(msgbox != NULL);
    if(msgbox != NULL) {
        CHECK_STR(m_string_get_cstr(msgbox->title), "F95zone forum error");
        msgbox_free(msgbox);
    }
    CHECK_INT(error_served, 2);
    CHECK(login_done);
    CHECK_INT(login_served, 2);
    CHECK(msgbox_ptr_list_empty_p(f.app->msgboxes));
    CHECK(app_import_list_empty_p(f.app->imports));
    fixture_free(&f);
}

// Python's latest_updates_search() with the sanitized query
TEST(search) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    app_search(f.app, APP_SEARCH_COMICS, true, "The #1 Witcher's tale", false);
    const bool running = app_search_state(f.app) == APP_SEARCH_RUNNING;
    const bool done = WAIT_FOR(f.app, app_search_state(f.app) != APP_SEARCH_RUNNING);
    const f95zone_search_result_array_t* results = app_search_results(f.app);
    const char* path = m_string_get_cstr(f.http.requests);
    const char* expected =
        "/sam/latest_alpha/latest_data.php?cmd=list&cat=comics&page=1&creator=%231%20Witcher%20"
        "tale&sort=likes&rows=15&_=";

    CHECK(running);
    CHECK(done);
    CHECK_INT(app_search_state(f.app), APP_SEARCH_DONE);
    CHECK_STR(app_search_query(f.app), "#1 Witcher tale");
    CHECK(strncmp(path, expected, strlen(expected)) == 0);
    CHECK_INT(f95zone_search_result_array_size(*results), 1);
    if(f95zone_search_result_array_size(*results) == 1) {
        const f95zone_search_result_t* result = f95zone_search_result_array_get(*results, 0);
        CHECK_STR(m_string_get_cstr((*result)->title), "Found");
        CHECK_INT((*result)->id, 42);
    }
    fixture_free(&f);
}

// The first search doesn't log in like Python, searching again does and then retries
TEST(search_login) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    f.server.search_logged_out = 2;
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"new\"}\n");
    fixture_write(&f, "hold", "");
    m_string_t configs;
    m_string_init(configs);

    app_search(f.app, APP_SEARCH_GAMES, false, "game", false);
    const bool needs_login = WAIT_FOR(f.app, app_search_state(f.app) == APP_SEARCH_LOGIN);
    fixture_configs(&f, configs);
    const bool no_window = m_string_empty_p(configs);
    app_search(f.app, APP_SEARCH_GAMES, false, "game", true);
    const bool done = WAIT_FOR(f.app, app_search_state(f.app) == APP_SEARCH_DONE);
    fixture_configs(&f, configs);

    CHECK(needs_login);
    CHECK(no_window);
    CHECK(done);
    CHECK(strstr(m_string_get_cstr(configs), "Login to F95zone") != NULL);
    CHECK_INT(fixture_served(&f), 3);
    CHECK_INT(f95zone_search_result_array_size(*app_search_results(f.app)), 1);
    m_string_clear(configs);
    fixture_free(&f);
}

// Only the last search counts
TEST(search_replaced) {
    fixture_t f;
    fixture_init(&f, SERVER_RATELIMIT, 1);
    app_f95zone_set_waits(f.app, 5000, 120000, 0);
    app_search(f.app, APP_SEARCH_GAMES, false, "first", false);
    const bool sleeping = WAIT_FOR(f.app, app_f95zone_ratelimited(f.app));
    app_search(f.app, APP_SEARCH_GAMES, false, "second", false);
    const bool done = WAIT_FOR(f.app, app_search_state(f.app) == APP_SEARCH_DONE);
    CHECK(sleeping);
    CHECK(done);
    CHECK(!app_f95zone_ratelimited(f.app));
    CHECK_STR(app_search_query(f.app), "second");
    CHECK_INT(fixture_served(&f), 2);
    fixture_free(&f);
}

static bool fixture_login_open(fixture_t* f) {
    m_string_t configs;
    m_string_init(configs);
    fixture_configs(f, configs);
    const bool open = strstr(m_string_get_cstr(configs), "Login to F95zone") != NULL &&
                      !app_webview_array_empty_p(f->app->webviews);
    m_string_clear(configs);
    return open;
}

// Cancelling a refresh closes the login window it opened, without saving its cookies like Python
TEST(refresh_cancel_login) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const notifs[] = {NOTIFS_GUEST};
    fixture_notifs(&f, notifs, ARRAY_LEN(notifs));
    f.server.logged_out = 1;
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"xf_csrf\",\"value\":\"c\"}\n");
    fixture_write(&f, "hold", "");
    app_notifs_check(f.app);
    const bool opened = WAIT_FOR(f.app, fixture_login_open(&f));
    app_refresh_cancel(f.app);
    const bool ended = !f.app->refresh.active;
    const bool closed = app_webview_array_empty_p(f.app->webviews);
    const bool saved = fixture_cookie_get(&f, "xf_csrf") != NULL;
    CHECK(opened);
    CHECK(ended);
    CHECK(f.app->refresh.failed);
    CHECK(closed);
    CHECK(!saved);
    CHECK(msgbox_ptr_list_empty_p(f.app->msgboxes));
    fixture_free(&f);
}

// Others still waiting for the login keep the window open
TEST(refresh_cancel_login_shared) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const notifs[] = {NOTIFS_GUEST};
    fixture_notifs(&f, notifs, ARRAY_LEN(notifs));
    f.server.logged_out = 1;
    fixture_write(&f, "hold", "");
    login_result_t other = {};
    app_notifs_check(f.app);
    const bool opened = WAIT_FOR(f.app, fixture_login_open(&f));
    app_f95zone_login(f.app, false, login_done, &other);
    app_refresh_cancel(f.app);
    const bool ended = !f.app->refresh.active;
    const bool open = !app_webview_array_empty_p(f.app->webviews) && !other.done;
    // Closed by the user, here when the fake one gives up after a while
    const bool other_done = WAIT_FOR(f.app, other.done);
    CHECK(opened);
    CHECK(ended);
    CHECK(open);
    CHECK(other_done);
    CHECK_INT(other.result, APP_F95ZONE_LOGIN_FAILED);
    fixture_free(&f);
}

// And the captcha prompt nothing waits for anymore goes away
TEST(refresh_cancel_captcha) {
    fixture_t f;
    fixture_init(&f, SERVER_CAPTCHA, 1);
    app_notifs_check(f.app);
    const bool prompted = WAIT_FOR(f.app, app_f95zone_captcha_prompt(f.app) != 0);
    app_refresh_cancel(f.app);
    const bool ended = !f.app->refresh.active;
    const bool gone = app_f95zone_captcha_prompt(f.app) == 0;
    CHECK(prompted);
    CHECK(ended);
    CHECK(gone);
    fixture_free(&f);
}

#define DDL_LIST                                                                               \
    "{\"status\":\"ok\",\"msg\":{\"session\":\"s 1\",\"files\":{\"[SPOILER=Win]\":{\"Game\":{" \
    "\"file_id\":\"f1\",\"filename\":\"../game.txt\",\"size\":12,\"date\":\"2024-03-05\","     \
    "\"hash\":\"87758871F598E1A3B4679953589AE2F57A0BB43C\"}}}}}"

static void fixture_ddl(fixture_t* f, const char* const* ddl, size_t count) {
    plat_mutex_acquire(f->http.mutex, PLAT_TIMEOUT_FOREVER);
    f->server.ddl = ddl;
    f->server.ddl_count = count;
    plat_mutex_release(f->http.mutex);
}

TEST(ddl_list) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const ddl[] = {DDL_LIST};
    fixture_ddl(&f, ddl, ARRAY_LEN(ddl));
    app_ddl_list(f.app, 42);
    const bool loading = app_ddl_state(f.app) == APP_DDL_LOADING;
    const bool done = WAIT_FOR(f.app, app_ddl_state(f.app) != APP_DDL_LOADING);
    CHECK(loading);
    CHECK(done);
    CHECK_INT(app_ddl_state(f.app), APP_DDL_DONE);
    CHECK_INT(f95zone_ddl_section_array_size(*app_ddl_sections(f.app)), 1);
    CHECK(strstr(m_string_get_cstr(f.http.heads), "POST /sam/dddl.php?raw=1 ") != NULL);
    fixture_free(&f);
}

// Logs in once like Python, then tries again
TEST(ddl_login) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const ddl[] = {"{\"status\":\"error\",\"msg\":\"Not logged in\"}", DDL_LIST};
    fixture_ddl(&f, ddl, ARRAY_LEN(ddl));
    f.server.logged_out = 1;
    fixture_write(
        &f,
        "events.txt",
        "{\"event\":\"cookie\",\"name\":\"xf_user\",\"value\":\"new\"}\n");
    app_ddl_list(f.app, 42);
    const bool done = WAIT_FOR(f.app, app_ddl_state(f.app) == APP_DDL_DONE);
    m_string_t configs;
    m_string_init(configs);
    fixture_configs(&f, configs);
    CHECK(done);
    CHECK(strstr(m_string_get_cstr(configs), "Login to F95zone") != NULL);
    m_string_clear(configs);
    fixture_free(&f);
}

// Not logging in closes the popup like Python
TEST(ddl_login_failed) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const ddl[] = {"{\"status\":\"error\",\"msg\":\"Not logged in\"}"};
    fixture_ddl(&f, ddl, ARRAY_LEN(ddl));
    // Python checks the login again after the window
    f.server.logged_out = 2;
    app_ddl_list(f.app, 42);
    const bool closed = WAIT_FOR(f.app, app_ddl_state(f.app) == APP_DDL_CLOSED);
    CHECK(closed);
    fixture_free(&f);
}

TEST(ddl_not_donor) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const ddl[] = {
        "{\"status\":\"error\",\"msg\":\"Not a donor\"}",
        "{\"status\":\"error\",\"msg\":\"Other\"}",
    };
    fixture_ddl(&f, ddl, ARRAY_LEN(ddl));
    app_ddl_list(f.app, 42);
    const bool message = WAIT_FOR(f.app, app_ddl_state(f.app) == APP_DDL_MESSAGE);
    const bool no_error = msgbox_ptr_list_empty_p(f.app->msgboxes);
    CHECK(message);
    CHECK(no_error);
    CHECK_STR(app_ddl_message(f.app), "You don't have access to F95zone Donor DDL Service!");
    app_ddl_list(f.app, 42);
    const bool failed = WAIT_FOR(f.app, app_ddl_state(f.app) == APP_DDL_FAILED);
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    CHECK(failed);
    CHECK(msgbox != NULL);
    if(msgbox != NULL) {
        CHECK_MSTR(msgbox->title, "F95zone API error");
        msgbox_free(msgbox);
    }
    fixture_free(&f);
}

typedef struct {
    bool done;
    m_string_t url;
} ddl_link_t;

static void ddl_link_done(app_t* app, void* ctx, const char* url, const cookie_dict_t cookies) {
    UNUSED(app);
    UNUSED(cookies);
    ddl_link_t* link = ctx;
    link->done = true;
    m_string_set_cstr(link->url, url != NULL ? url : "(null)");
}

TEST(ddl_download) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    char link[256];
    snprintf(
        link,
        sizeof(link),
        "{\"status\":\"ok\",\"msg\":{\"url\":\"%s/files/game.txt\",\"cookie\":{\"dl\":\"1\"}}}",
        m_string_get_cstr(f.host));
    const char* const ddl[] = {DDL_LIST, link};
    fixture_ddl(&f, ddl, ARRAY_LEN(ddl));
    plat_path_t* downloads = fixture_path(&f, "Downloads");
    plat_path_set(f.app->settings->downloads_dir[PLAT_OS], plat_path_cstr(downloads));
    game_t* game = app_game_create(f.app, 42);
    m_string_set_cstr(game->name, "Tom & Jerry's Very Long Game Name: The Sequel");
    app_ddl_list(f.app, 42);
    const bool listed = WAIT_FOR(f.app, app_ddl_state(f.app) == APP_DDL_DONE);
    CHECK(listed);
    const f95zone_ddl_section_t* section = f95zone_ddl_section_array_get(
        *app_ddl_sections(f.app),
        0);
    const f95zone_ddl_file_t* file = f95zone_ddl_file_array_get((*section)->files, 0);

    // Copying gets the link only
    ddl_link_t copied = {.done = false};
    m_string_init(copied.url);
    app_ddl_link(f.app, file, ddl_link_done, &copied);
    const bool linked = WAIT_FOR(f.app, copied.done);
    const char* heads = m_string_get_cstr(f.http.heads);
    CHECK(linked);
    m_string_t expected;
    m_string_init_printf(expected, "%s/files/game.txt", m_string_get_cstr(f.host));
    CHECK_STR(m_string_get_cstr(copied.url), m_string_get_cstr(expected));
    m_string_clear(expected);
    m_string_clear(copied.url);

    app_ddl_download(f.app, game, file);
    app_download_t* download = app_download_find(f.app, "42/../game.txt");
    CHECK(download != NULL);
    CHECK_INT(download->state, APP_DOWNLOAD_PREPARING);
    // Only once
    app_ddl_download(f.app, game, file);
    CHECK_INT(app_download_ptr_array_size(f.app->downloads), 1);
    const bool done = WAIT_FOR(f.app, download->state == APP_DOWNLOAD_STOPPED);
    heads = m_string_get_cstr(f.http.heads);
    CHECK(done);
    CHECK_MSTR(download->error, "");
    CHECK_MSTR(download->name, "game.txt");
    // Python's clean_str(game.name)[:32], and the file name can't leave it
    plat_path_join(downloads, "Tom and Jerrys Very Long Game Na/game.txt");
    CHECK_STR(plat_path_cstr(download->path), plat_path_cstr(downloads));
    CHECK(plat_path_is_file(downloads));
    CHECK(strstr(heads, "GET /files/game.txt ") != NULL);
    CHECK(strstr(heads, "\r\nCookie: dl=1\r\n") != NULL);
    plat_path_free(downloads);
    fixture_free(&f);
}

// It's forgotten when the link can't be had
TEST(ddl_download_link_failed) {
    fixture_t f;
    fixture_init(&f, SERVER_OK, 0);
    static const char* const ddl[] = {DDL_LIST, "{\"status\":\"error\",\"msg\":\"Expired\"}"};
    fixture_ddl(&f, ddl, ARRAY_LEN(ddl));
    game_t* game = app_game_create(f.app, 42);
    app_ddl_list(f.app, 42);
    const bool listed = WAIT_FOR(f.app, app_ddl_state(f.app) == APP_DDL_DONE);
    CHECK(listed);
    const f95zone_ddl_section_t* section = f95zone_ddl_section_array_get(
        *app_ddl_sections(f.app),
        0);
    app_ddl_download(f.app, game, f95zone_ddl_file_array_get((*section)->files, 0));
    const bool removed = WAIT_FOR(f.app, app_download_ptr_array_empty_p(f.app->downloads));
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    CHECK(removed);
    CHECK(msgbox != NULL);
    if(msgbox != NULL) msgbox_free(msgbox);
    fixture_free(&f);
}

#endif
