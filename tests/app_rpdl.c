#define TEST_SUITE "app_rpdl"
#include "test.h"

#include <sys/stat.h>

#include "app/_app.h"
#include "http_server.h"

#define TORRENT(announce)                                         \
    "d8:announce" announce "4:infod6:lengthi12e4:name9:Game v1.0" \
    "12:piece lengthi16384e6:pieces0:ee"
#define TORRENT_OK TORRENT("38:https://tracker.rpdl.net/announce/abcd")

typedef struct {
    bool login_ok;
    bool register_ok;
    int32_t logins;
    int32_t downloads;
} server_t;

typedef struct {
    plat_path_t* dir;
    app_t* app;
    http_server_t http;
    server_t server;
    m_string_t host;
    plat_path_t* opened;
    m_string_t tmpdir;
} fixture_t;

static int32_t server_handler(void* ctx, const char* path, m_string_ptr body) {
    fixture_t* f = ctx;
    server_t* server = &f->server;
    const char* head = f->http.head;
    if(strncmp(path, "/api/torrents?", 14) == 0) {
        m_string_set_cstr(
            body,
            "{\"data\":{\"results\":[{\"torrent_id\":7,\"title\":\"Game\",\"file_size\":2048,"
            "\"seeders\":3,\"leechers\":1,\"upload_date\":1700000000}]}}");
        return 200;
    }
    if(strcmp(path, "/api/user/login") == 0) {
        server->logins++;
        if(!server->login_ok) {
            m_string_set_cstr(body, "{\"error\":\"Wrong password.\"}");
            return 401;
        }
        m_string_set_cstr(body, "{\"data\":{\"username\":\"User\",\"token\":\"tok\"}}");
        return 200;
    }
    if(strcmp(path, "/api/user/register") == 0) {
        if(!server->register_ok) {
            m_string_set_cstr(body, "{\"error\":\"Username taken.\"}");
            return 400;
        }
        return 201;
    }
    if(strcmp(path, "/api/torrent/download/7") == 0) {
        server->downloads++;
        if(strstr(head, "\r\nAuthorization: Bearer tok\r\n") != NULL) {
            m_string_set_cstr(body, TORRENT_OK);
        } else {
            m_string_set_cstr(body, "{\"error\":\"Token expired. Log in again.\"}");
        }
        return 200;
    }
    return 404;
}

static plat_path_t* fixture_path(fixture_t* f, const char* name) {
    plat_path_t* path = plat_path_dup(f->dir);
    plat_path_join(path, name);
    return path;
}

static void fixture_init(fixture_t* f) {
    f->dir = test_temp_dir_init();
    f->app = app_init(f->dir, NULL);
    plat_assert(f->app != NULL);
    f->app->rpc_port = 0;
    f->app->notify_bus = "";
    f->server = (server_t){.login_ok = true, .register_ok = true};
    http_server_init(&f->http, server_handler, f);
    m_string_init_printf(f->host, "http://127.0.0.1:%d", f->http.port);
    f->app->rpdl_host = m_string_get_cstr(f->host);
    plat_path_t* downloads = fixture_path(f, "Downloads");
    plat_path_set(f->app->settings->downloads_dir[PLAT_OS], plat_path_cstr(downloads));
    plat_path_free(downloads);

    plat_path_t* recorder = fixture_path(f, "recorder.sh");
    const char* script = "#!/bin/sh\nprintf '%s\\n' \"$1\" >> \"$(dirname \"$0\")/opened.txt\"\n";
    plat_path_write_raw(recorder, script, strlen(script));
    chmod(plat_path_cstr(recorder), 0755);
    // Kept for the app
    f->opened = recorder;
    f->app->open_util = plat_path_cstr(f->opened);
    // Temp torrents and their cleanup stay in here
    const char* tmpdir = getenv("TMPDIR");
    m_string_init_set_cstr(f->tmpdir, tmpdir != NULL ? tmpdir : "");
    setenv("TMPDIR", plat_path_cstr(f->dir), 1);
}

static void fixture_free(fixture_t* f) {
    app_free(f->app);
    if(m_string_empty_p(f->tmpdir)) {
        unsetenv("TMPDIR");
    } else {
        setenv("TMPDIR", m_string_get_cstr(f->tmpdir), 1);
    }
    m_string_clear(f->tmpdir);
    http_server_free(&f->http);
    m_string_clear(f->host);
    plat_path_free(f->opened);
    test_temp_dir_free(f->dir);
}

static void fixture_login(
    fixture_t* f,
    const char* username,
    const char* password,
    const char* token) {
    m_string_set_cstr(f->app->settings->rpdl_username, username);
    m_string_set_cstr(f->app->settings->rpdl_password, password);
    m_string_set_cstr(f->app->settings->rpdl_token, token);
}

// What the default app was asked to open, one per line
static void fixture_opened(fixture_t* f, m_string_ptr out) {
    m_string_reset(out);
    plat_path_t* path = fixture_path(f, "opened.txt");
    if(plat_path_is_file(path)) plat_path_read_text(path, out);
    plat_path_free(path);
}

static bool fixture_any_opened(fixture_t* f) {
    m_string_t opened;
    m_string_init(opened);
    fixture_opened(f, opened);
    const bool any = !m_string_empty_p(opened);
    m_string_clear(opened);
    return any;
}

static int32_t fixture_count(fixture_t* f, const int32_t* counter) {
    plat_mutex_acquire(f->http.mutex, PLAT_TIMEOUT_FOREVER);
    const int32_t count = *counter;
    plat_mutex_release(f->http.mutex);
    return count;
}

#define WAIT_FOR(cond)                                   \
    ({                                                   \
        bool _done = false;                              \
        for(int32_t _i = 0; _i < 2000 && !_done; _i++) { \
            plat_run_tick();                             \
            _done = (cond);                              \
            if(!_done) plat_time_sleep_ms(5);            \
        }                                                \
        _done;                                           \
    })

TEST(search) {
    fixture_t f;
    fixture_init(&f);
    app_rpdl_search(f.app, "Game Name&");
    CHECK_INT(app_rpdl_search_state(f.app), APP_RPDL_SEARCH_RUNNING);
    CHECK(WAIT_FOR(app_rpdl_search_state(f.app) != APP_RPDL_SEARCH_RUNNING));
    CHECK_INT(app_rpdl_search_state(f.app), APP_RPDL_SEARCH_DONE);
    CHECK_INT(rpdl_torrent_array_size(*app_rpdl_search_results(f.app)), 1);
    CHECK_MSTR(f.http.requests, "/api/torrents?search=Game%20Name%26&sort=uploaded_DESC\n");
    m_string_t page;
    m_string_init(page);
    app_rpdl_torrent_page(f.app, 7, page);
    CHECK(m_string_end_with_str_p(page, "/torrent/7"));
    m_string_clear(page);
    fixture_free(&f);
}

// Logs in with the saved login without asking, and saves the torrent by its name
TEST(save_with_saved_login) {
    fixture_t f;
    fixture_init(&f);
    fixture_login(&f, "user", "pass", "");
    app_rpdl_torrent(f.app, 7, true);
    CHECK(WAIT_FOR(fixture_any_opened(&f)));
    CHECK_INT(app_rpdl_login_prompt(f.app), 0);
    CHECK_MSTR(f.app->settings->rpdl_token, "tok");
    CHECK_MSTR(f.app->settings->rpdl_username, "User");
    plat_path_t* torrent = fixture_path(&f, "Downloads/Game v1.0.torrent");
    m_string_t opened, expected;
    m_string_init(opened);
    m_string_init_printf(expected, "%s\n", plat_path_cstr(torrent));
    fixture_opened(&f, opened);
    CHECK_MSTR(opened, m_string_get_cstr(expected));
    m_string_t text;
    m_string_init(text);
    CHECK(plat_path_read_text(torrent, text));
    CHECK_MSTR(text, TORRENT_OK);
    m_string_clear(text);
    m_string_clear(opened);
    m_string_clear(expected);
    plat_path_free(torrent);
    fixture_free(&f);
}

// An expired token is dropped and it logs in again once, then opens it from a temp file
TEST(open_token_expired) {
    fixture_t f;
    fixture_init(&f);
    fixture_login(&f, "user", "pass", "old");
    app_rpdl_torrent(f.app, 7, false);
    CHECK(WAIT_FOR(fixture_any_opened(&f)));
    CHECK_INT(fixture_count(&f, &f.server.downloads), 2);
    CHECK_INT(fixture_count(&f, &f.server.logins), 1);
    m_string_t opened, prefix;
    m_string_init(opened);
    m_string_init_printf(prefix, "%s/F95Checker-Temp-", plat_path_cstr(f.dir));
    fixture_opened(&f, opened);
    CHECK(m_string_start_with_str_p(opened, m_string_get_cstr(prefix)));
    CHECK(m_string_end_with_str_p(opened, ".torrent\n"));
    m_string_clear(opened);
    m_string_clear(prefix);
    fixture_free(&f);
}

// Without a login it asks, and keeps asking until it works
TEST(login_prompt) {
    fixture_t f;
    fixture_init(&f);
    f.server.login_ok = false;
    app_rpdl_torrent(f.app, 7, false);
    const uint32_t prompt = app_rpdl_login_prompt(f.app);
    CHECK(prompt != 0);
    CHECK_STR(app_rpdl_login_message(f.app), "Missing credentials");
    CHECK_INT(fixture_count(&f, &f.server.logins), 0);

    fixture_login(&f, "user", "wrong", "");
    app_rpdl_login_submit(f.app);
    CHECK(app_rpdl_login_busy(f.app));
    CHECK(WAIT_FOR(!app_rpdl_login_busy(f.app)));
    CHECK_STR(app_rpdl_login_message(f.app), "Wrong password.");
    CHECK_INT(app_rpdl_login_prompt(f.app), prompt);
    // Only the first try resets the saved login
    CHECK_MSTR(f.app->settings->rpdl_username, "user");

    f.server.login_ok = true;
    app_rpdl_login_submit(f.app);
    CHECK(WAIT_FOR(fixture_any_opened(&f)));
    CHECK_INT(app_rpdl_login_prompt(f.app), 0);
    fixture_free(&f);
}

// A saved login that doesn't work is forgotten like Python, then it asks
TEST(saved_login_reset) {
    fixture_t f;
    fixture_init(&f);
    f.server.login_ok = false;
    fixture_login(&f, "user", "wrong", "");
    app_rpdl_torrent(f.app, 7, true);
    CHECK(WAIT_FOR(app_rpdl_login_prompt(f.app) != 0));
    CHECK_STR(app_rpdl_login_message(f.app), "Wrong password.");
    CHECK_MSTR(f.app->settings->rpdl_username, "");
    CHECK_MSTR(f.app->settings->rpdl_password, "");
    fixture_free(&f);
}

TEST(login_cancel) {
    fixture_t f;
    fixture_init(&f);
    app_rpdl_torrent(f.app, 7, false);
    app_rpdl_torrent(f.app, 7, true);
    CHECK(app_rpdl_login_prompt(f.app) != 0);
    app_rpdl_login_cancel(f.app);
    CHECK_INT(app_rpdl_login_prompt(f.app), 0);
    plat_time_sleep_ms(50);
    plat_run_tick();
    CHECK(!fixture_any_opened(&f));
    CHECK_INT(fixture_count(&f, &f.server.downloads), 0);
    fixture_free(&f);
}

// Quitting while asking gives up on the torrents
TEST(quit_while_asking) {
    fixture_t f;
    fixture_init(&f);
    app_rpdl_torrent(f.app, 7, false);
    CHECK(app_rpdl_login_prompt(f.app) != 0);
    fixture_free(&f);
}

TEST(registration) {
    fixture_t f;
    fixture_init(&f);
    fixture_login(&f, "user", "pass", "");
    app_rpdl_register_submit(f.app, "");
    CHECK_STR(app_rpdl_register_message(f.app), "Missing credentials");
    f.server.register_ok = false;
    app_rpdl_register_submit(f.app, "pass");
    CHECK(WAIT_FOR(!app_rpdl_login_busy(f.app)));
    CHECK_STR(app_rpdl_register_message(f.app), "Username taken.");
    CHECK(!app_rpdl_registered(f.app));
    f.server.register_ok = true;
    app_rpdl_register_submit(f.app, "pass");
    CHECK(WAIT_FOR(!app_rpdl_login_busy(f.app)));
    CHECK_STR(app_rpdl_register_message(f.app), "");
    CHECK(app_rpdl_registered(f.app));
    CHECK(!app_rpdl_registered(f.app));
    fixture_free(&f);
}
