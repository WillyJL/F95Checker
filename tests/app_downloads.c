#define TEST_SUITE "app_downloads"
#include "test.h"

#include "app/app.h"
#include "archives.h"
#include "http_server.h"

#define CONTENT_SIZE 1000
#define CONTENT_SHA1 "0c1e754ad8a0130e18bf2d3b0a57e29ad95e75cd"
#define ZIP_SHA1     "1a665a07fb257db97d0be7349f9d35812358f5f9"
// Most of the content the server sends at once on the cut paths
#define CUT_SIZE     400

typedef struct {
    http_server_t http;
    char content[CONTENT_SIZE + 1];
    int32_t flaky;
    atomic_bool hold;
    // The handler holds the server's mutex meanwhile
    atomic_bool holding;
} server_t;

typedef struct {
    plat_path_t* dir;
    app_t* app;
    server_t server;
    m_string_t url;
} fixture_t;

static void server_full(server_t* server, m_string_ptr body, const char* extra) {
    m_string_printf(
        body,
        "HTTP/1.1 200 OK\r\n%sContent-Length: %d\r\nConnection: close\r\n\r\n%s",
        extra,
        CONTENT_SIZE,
        server->content);
}

// Says it's all there but sends only part of it, from the range if there is one
static void server_cut(server_t* server, m_string_ptr body, bool ranges) {
    const char* range = strstr(server->http.head, "\r\nRange: bytes=");
    const int32_t start = range != NULL ? atoi(range + strlen("\r\nRange: bytes=")) : 0;
    const int32_t end = MIN(start + CUT_SIZE, CONTENT_SIZE);
    if(range != NULL) {
        m_string_printf(
            body,
            "HTTP/1.1 206 Partial Content\r\nAccept-Ranges: bytes\r\nContent-Range: bytes "
            "%d-%d/%d\r\nContent-Length: %d\r\nConnection: close\r\n\r\n",
            start,
            CONTENT_SIZE - 1,
            CONTENT_SIZE,
            CONTENT_SIZE - start);
    } else {
        m_string_printf(
            body,
            "HTTP/1.1 200 OK\r\n%sContent-Length: %d\r\nConnection: close\r\n\r\n",
            ranges ? "Accept-Ranges: bytes\r\n" : "",
            CONTENT_SIZE);
    }
    m_string_cat_printf(body, "%.*s", end - start, server->content + start);
}

static int32_t server_handler(void* ctx, const char* path, m_string_ptr body) {
    server_t* server = ctx;
    if(strcmp(path, "/file") == 0) {
        server_full(server, body, "Accept-Ranges: bytes\r\n");
    } else if(strcmp(path, "/cut") == 0) {
        server_cut(server, body, true);
    } else if(strcmp(path, "/cut-no-ranges") == 0) {
        server_cut(server, body, false);
    } else if(strcmp(path, "/ignore-range") == 0) {
        if(strstr(server->http.head, "\r\nRange: ") != NULL) {
            server_full(server, body, "");
        } else {
            server_cut(server, body, true);
        }
    } else if(strcmp(path, "/game.zip") == 0) {
        m_string_printf(
            body,
            "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
            sizeof(test_zip));
        server->http.raw = test_zip;
        server->http.raw_size = sizeof(test_zip);
    } else if(strcmp(path, "/flaky") == 0) {
        if(server->flaky++ == 0) {
            m_string_set_cstr(body, "not yet");
            return 404;
        }
        server_full(server, body, "");
    } else if(strcmp(path, "/hold") == 0) {
        atomic_store(&server->holding, true);
        while(atomic_load(&server->hold)) {
            plat_time_sleep_ms(5);
        }
        server_full(server, body, "");
    } else {
        m_string_set_cstr(body, "nope");
        return 404;
    }
    return 0;
}

static void fixture_init(fixture_t* f) {
    f->dir = test_temp_dir_init();
    f->app = app_init(f->dir);
    plat_assert(f->app != NULL);
    f->app->rpc_port = 0;
    f->app->notify_bus = "";
    f->server = (server_t){.flaky = 0};
    atomic_init(&f->server.hold, false);
    atomic_init(&f->server.holding, false);
    for(int32_t i = 0; i < CONTENT_SIZE; i++) {
        f->server.content[i] = (char)('a' + i % 26);
    }
    f->server.content[CONTENT_SIZE] = '\0';
    http_server_init(&f->server.http, server_handler, &f->server);
    m_string_init(f->url);
}

static void fixture_free(fixture_t* f) {
    app_free(f->app);
    http_server_free(&f->server.http);
    m_string_clear(f->url);
    test_temp_dir_free(f->dir);
}

static plat_path_t* fixture_path(fixture_t* f, const char* name) {
    plat_path_t* path = plat_path_dup(f->dir);
    plat_path_join(path, name);
    return path;
}

static app_download_t* fixture_start(fixture_t* f, const char* path, const char* sha1) {
    plat_path_t* file = fixture_path(f, "Downloads/Game/file.txt");
    app_download_t* download = app_download_add(f->app, path, "file.txt", file, 1, sha1);
    plat_path_free(file);
    plat_assert(download != NULL);
    m_string_printf(f->url, "http://127.0.0.1:%d%s", f->server.http.port, path);
    cookie_dict_t cookies;
    cookie_dict_init(cookies);
    m_string_t key, value;
    m_string_init_set_cstr(key, "dl");
    m_string_init_set_cstr(value, "abc");
    cookie_dict_set_at(cookies, key, value);
    m_string_clear(key);
    m_string_clear(value);
    app_download_start(f->app, download, m_string_get_cstr(f->url), cookies);
    cookie_dict_clear(cookies);
    return download;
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

static int32_t fixture_requests(fixture_t* f) {
    plat_mutex_acquire(f->server.http.mutex, PLAT_TIMEOUT_FOREVER);
    int32_t count = 0;
    for(const char* c = m_string_get_cstr(f->server.http.requests); *c != '\0'; c++) {
        count += *c == '\n';
    }
    plat_mutex_release(f->server.http.mutex);
    return count;
}

static int64_t fixture_file_size(fixture_t* f, const char* name) {
    plat_path_t* path = fixture_path(f, name);
    FILE* file = plat_path_open(path, "rb");
    plat_path_free(path);
    if(file == NULL) return -1;
    fseek(file, 0, SEEK_END);
    const int64_t size = ftell(file);
    fclose(file);
    return size;
}

static bool fixture_file_is(fixture_t* f, const char* name, const char* expected) {
    plat_path_t* path = fixture_path(f, name);
    m_string_t text;
    m_string_init(text);
    const bool same = plat_path_read_text(path, text) && m_string_equal_cstr_p(text, expected);
    m_string_clear(text);
    plat_path_free(path);
    return same;
}

TEST(download) {
    fixture_t f;
    fixture_init(&f);
    app_download_t* download = fixture_start(&f, "/file", CONTENT_SHA1);
    CHECK_INT(download->state, APP_DOWNLOAD_DOWNLOADING);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK_MSTR(download->error, "");
    CHECK_INT(download->progress, CONTENT_SIZE);
    CHECK_INT(download->total, CONTENT_SIZE);
    CHECK(!app_download_failed(download));
    CHECK(fixture_file_is(&f, "Downloads/Game/file.txt", f.server.content));
    // Not an archive
    CHECK_MSTR(download->extracted, "");
    CHECK(strstr(m_string_get_cstr(f.server.http.heads), "\r\nCookie: dl=abc\r\n") != NULL);
    // Only once
    CHECK(app_download_add(f.app, "/file", "file.txt", download->path, 1, NULL) == NULL);
    CHECK(app_download_find(f.app, "/file") == download);
    fixture_free(&f);
}

TEST(extract_and_delete) {
    fixture_t f;
    fixture_init(&f);
    f.app->settings->downloads_extract = true;
    plat_path_t* file = fixture_path(&f, "Downloads/Game/game.zip");
    app_download_t* download = app_download_add(f.app, "1/game.zip", "game.zip", file, 1, ZIP_SHA1);
    m_string_printf(f.url, "http://127.0.0.1:%d/game.zip", f.server.http.port);
    cookie_dict_t cookies;
    cookie_dict_init(cookies);
    app_download_start(f.app, download, m_string_get_cstr(f.url), cookies);
    cookie_dict_clear(cookies);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK_MSTR(download->error, "");
    plat_path_t* extracted = fixture_path(&f, "Downloads/Game/game");
    CHECK_MSTR(download->extracted, plat_path_cstr(extracted));
    CHECK(fixture_file_is(&f, "Downloads/Game/game/game/readme.txt", "hello zip"));

    app_download_delete(f.app, download);
    CHECK(WAIT_FOR(app_download_find(f.app, "1/game.zip") == NULL));
    CHECK(!plat_path_is_file(file));
    CHECK(!plat_path_is_dir(extracted));
    plat_path_parent(file);
    CHECK(!plat_path_is_dir(file));
    plat_path_parent(file);
    CHECK(plat_path_is_dir(file));
    plat_path_free(file);
    plat_path_free(extracted);
    fixture_free(&f);
}

TEST(extract_disabled) {
    fixture_t f;
    fixture_init(&f);
    f.app->settings->downloads_extract = false;
    plat_path_t* file = fixture_path(&f, "Downloads/Game/game.zip");
    app_download_t* download = app_download_add(f.app, "1/game.zip", "game.zip", file, 1, NULL);
    plat_path_free(file);
    m_string_printf(f.url, "http://127.0.0.1:%d/game.zip", f.server.http.port);
    cookie_dict_t cookies;
    cookie_dict_init(cookies);
    app_download_start(f.app, download, m_string_get_cstr(f.url), cookies);
    cookie_dict_clear(cookies);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK(!app_download_failed(download));
    CHECK_MSTR(download->extracted, "");
    fixture_free(&f);
}

TEST(resume) {
    fixture_t f;
    fixture_init(&f);
    app_download_t* download = fixture_start(&f, "/cut", CONTENT_SHA1);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK_MSTR(download->error, "");
    CHECK_INT(download->progress, CONTENT_SIZE);
    CHECK(fixture_file_is(&f, "Downloads/Game/file.txt", f.server.content));
    CHECK_INT(fixture_requests(&f), 3);
    const char* heads = m_string_get_cstr(f.server.http.heads);
    CHECK(strstr(heads, "\r\nRange: bytes=400-\r\n") != NULL);
    CHECK(strstr(heads, "\r\nRange: bytes=800-\r\n") != NULL);
    fixture_free(&f);
}

TEST(resume_range_ignored) {
    fixture_t f;
    fixture_init(&f);
    app_download_t* download = fixture_start(&f, "/ignore-range", CONTENT_SHA1);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK_MSTR(download->error, "");
    CHECK(fixture_file_is(&f, "Downloads/Game/file.txt", f.server.content));
    CHECK_INT(fixture_requests(&f), 2);
    fixture_free(&f);
}

TEST(no_resume_without_ranges) {
    fixture_t f;
    fixture_init(&f);
    app_download_t* download = fixture_start(&f, "/cut-no-ranges", NULL);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK(!m_string_empty_p(download->error));
    CHECK(app_download_failed(download));
    CHECK_INT(download->progress, CUT_SIZE);
    CHECK_INT(download->total, CONTENT_SIZE);
    CHECK_INT(fixture_requests(&f), 1);
    fixture_free(&f);
}

TEST(checksum_mismatch) {
    fixture_t f;
    fixture_init(&f);
    app_download_t* download = fixture_start(&f, "/file", ZIP_SHA1);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK_MSTR(download->error, "SHA1 checksum mismatch");
    CHECK(app_download_failed(download));
    fixture_free(&f);
}

TEST(error_status) {
    fixture_t f;
    fixture_init(&f);
    app_download_t* download = fixture_start(&f, "/missing", NULL);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK_MSTR(download->error, "The server responded with status 404");
    // Not the error page
    CHECK_INT(fixture_file_size(&f, "Downloads/Game/file.txt"), 0);
    fixture_free(&f);
}

TEST(stop) {
    fixture_t f;
    fixture_init(&f);
    atomic_store(&f.server.hold, true);
    app_download_t* download = fixture_start(&f, "/hold", NULL);
    CHECK(WAIT_FOR(atomic_load(&f.server.holding)));
    app_download_stop(f.app, download);
    CHECK(download->cancel);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    atomic_store(&f.server.hold, false);
    CHECK_MSTR(download->error, "Interrupted by user");
    app_download_remove(f.app, download);
    CHECK(app_download_find(f.app, "/hold") == NULL);
    // The files are kept
    CHECK_INT(fixture_file_size(&f, "Downloads/Game/file.txt"), 0);
    fixture_free(&f);
}

TEST(retry) {
    fixture_t f;
    fixture_init(&f);
    app_download_t* download = fixture_start(&f, "/flaky", NULL);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK(app_download_failed(download));
    app_download_retry(f.app, download);
    CHECK_INT(download->state, APP_DOWNLOAD_DELETING);
    CHECK(WAIT_FOR(download->state == APP_DOWNLOAD_STOPPED));
    CHECK_MSTR(download->error, "");
    CHECK(!app_download_failed(download));
    CHECK(fixture_file_is(&f, "Downloads/Game/file.txt", f.server.content));
    CHECK_INT(fixture_requests(&f), 2);
    fixture_free(&f);
}

TEST(quit_while_downloading) {
    fixture_t f;
    fixture_init(&f);
    atomic_store(&f.server.hold, true);
    app_download_t* download = fixture_start(&f, "/hold", NULL);
    CHECK(WAIT_FOR(atomic_load(&f.server.holding)));
    CHECK_INT(download->state, APP_DOWNLOAD_DOWNLOADING);
    app_free(f.app);
    f.app = NULL;
    atomic_store(&f.server.hold, false);
    http_server_free(&f.server.http);
    m_string_clear(f.url);
    test_temp_dir_free(f.dir);
}
