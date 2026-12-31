// For strcasestr()
#define _GNU_SOURCE
#define TEST_SUITE "net"
#include "test.h"

#include "net/_net.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <plat/_plat_app.h>
#include <signal.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <unistd.h>

#include <wolfssl/options.h>
#include <wolfssl/ssl.h>

#define USE_CERT_BUFFERS_2048
#include <wolfssl/certs_test.h>

#define WAIT_MS 10000

// TLS needs quite a bit, especially with sanitizers
#define CONNECTION_STACK (1024 * 1024)

#define BIG_SIZE (3 * 1024 * 1024)

// HTTP server that also acts as any kind of proxy, always connecting to itself

typedef struct {
    int listener;
    uint16_t port;
    plat_thread_t* thread;
    bool tls;
    // Close this many connections without a response
    atomic_int drops;
    atomic_int connections;
    atomic_int active;
    atomic_int max_active;
    atomic_bool quit;
    // What the last proxy request asked for
    m_string_t proxied;
} server_t;

M_ARRAY_DEF(thread_array, plat_thread_t*, M_PTR_OPLIST)
#define M_OPL_thread_array_t() M_ARRAY_OPLIST(thread_array, M_PTR_OPLIST)

typedef struct {
    server_t* server;
    int fd;
    WOLFSSL* ssl;
} connection_t;

static bool connection_read(connection_t* c, void* data, size_t size) {
    uint8_t* bytes = data;
    while(size > 0) {
        const ssize_t res = c->ssl != NULL ? wolfSSL_read(c->ssl, bytes, (int)size) :
                                             recv(c->fd, bytes, size, 0);
        if(res <= 0) return false;
        bytes += res;
        size -= res;
    }
    return true;
}

static bool connection_write(connection_t* c, const void* data, size_t size) {
    const uint8_t* bytes = data;
    while(size > 0) {
        const ssize_t res = c->ssl != NULL ? wolfSSL_write(c->ssl, bytes, (int)size) :
                                             send(c->fd, bytes, size, MSG_NOSIGNAL);
        if(res <= 0) return false;
        bytes += res;
        size -= res;
    }
    return true;
}

static void connection_print(connection_t* c, const char* fmt, ...) {
    m_string_t text;
    va_list args;
    va_start(args, fmt);
    m_string_init_vprintf(text, fmt, args);
    va_end(args);
    connection_write(c, m_string_get_cstr(text), m_string_size(text));
    m_string_clear(text);
}

// Up to and including the empty line, starting with what was already read
static bool connection_read_headers(connection_t* c, m_string_t headers) {
    while(!m_string_end_with_str_p(headers, "\r\n\r\n")) {
        char byte;
        if(!connection_read(c, &byte, 1)) return false;
        m_string_push_back(headers, byte);
    }
    return true;
}

static bool connection_read_until_null(connection_t* c, char* text, size_t size) {
    for(size_t i = 0; i < size; i++) {
        if(!connection_read(c, &text[i], 1)) return false;
        if(text[i] == '\0') return true;
    }
    return false;
}

static bool connection_proxy_socks4(connection_t* c) {
    uint8_t request[7];
    char user[64];
    if(!connection_read(c, request, sizeof(request))) return false;
    if(!connection_read_until_null(c, user, sizeof(user))) return false;
    m_string_printf(
        c->server->proxied,
        "socks4 %s %d.%d.%d.%d",
        user,
        request[3],
        request[4],
        request[5],
        request[6]);
    return connection_write(c, "\x00\x5A\x00\x00\x00\x00\x00\x00", 8);
}

static bool connection_proxy_socks5(connection_t* c) {
    uint8_t methods[255];
    uint8_t len;
    if(!connection_read(c, &len, 1) || !connection_read(c, methods, len)) return false;
    char user[256] = "";
    char password[256] = "";
    if(memchr(methods, 0x02, len) != NULL) {
        uint8_t version;
        connection_write(c, "\x05\x02", 2);
        if(!connection_read(c, &version, 1) || !connection_read(c, &len, 1)) return false;
        if(!connection_read(c, user, len) || !connection_read(c, &len, 1)) return false;
        if(!connection_read(c, password, len)) return false;
        connection_write(c, "\x01\x00", 2);
    } else {
        connection_write(c, "\x05\x00", 2);
    }

    uint8_t request[4];
    char host[256] = "not a hostname";
    uint8_t port[2];
    if(!connection_read(c, request, sizeof(request))) return false;
    if(request[3] == 0x03) {
        if(!connection_read(c, &len, 1) || !connection_read(c, host, len)) return false;
        host[len] = '\0';
    }
    if(!connection_read(c, port, sizeof(port))) return false;
    m_string_printf(c->server->proxied, "socks5 %s:%s %s", user, password, host);
    return connection_write(c, "\x05\x00\x00\x01\x00\x00\x00\x00\x00\x00", 10);
}

static void connection_respond(connection_t* c, m_string_t request, const char* path) {
    server_t* server = c->server;
    if(strcmp(path, "/redirect") == 0) {
        connection_print(
            c,
            "HTTP/1.1 302 Found\r\nX-From: redirect\r\nLocation: /echo\r\nContent-Length: "
            "5\r\nConnection: close\r\n\r\nmoved");
    } else if(strcmp(path, "/redirect-other") == 0) {
        // Same server, but it's a different host for the client
        connection_print(
            c,
            "HTTP/1.1 302 Found\r\nLocation: http://localhost:%d/echo\r\nContent-Length: "
            "0\r\nConnection: close\r\n\r\n",
            server->port);
    } else if(strcmp(path, "/missing") == 0) {
        connection_print(
            c,
            "HTTP/1.1 404 Not Found\r\nContent-Length: 4\r\nConnection: close\r\n\r\nnope");
    } else if(strcmp(path, "/big") == 0) {
        connection_print(
            c,
            "HTTP/1.1 200 OK\r\nContent-Length: %d\r\nConnection: close\r\n\r\n",
            BIG_SIZE);
        uint8_t chunk[4096];
        for(size_t i = 0; i < sizeof(chunk); i++) {
            chunk[i] = (uint8_t)i;
        }
        for(size_t i = 0; i < BIG_SIZE / sizeof(chunk); i++) {
            if(!connection_write(c, chunk, sizeof(chunk))) break;
        }
    } else if(strcmp(path, "/partial") == 0) {
        connection_print(
            c,
            "HTTP/1.1 200 OK\r\nContent-Length: 100\r\nConnection: close\r\n\r\npartial");
    } else if(strcmp(path, "/slow") == 0) {
        plat_time_sleep_ms(50);
        connection_print(c, "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    } else if(strcmp(path, "/hang") == 0) {
        while(!atomic_load(&server->quit)) {
            plat_time_sleep_ms(5);
        }
    } else {
        // Respond with the whole request
        int32_t body_size = 0;
        const char* length = strcasestr(m_string_get_cstr(request), "\r\nContent-Length: ");
        if(length != NULL) {
            body_size = atoi(strchr(length, ':') + 1);
        }
        for(int32_t i = 0; i < body_size; i++) {
            char byte;
            if(!connection_read(c, &byte, 1)) return;
            m_string_push_back(request, byte);
        }
        connection_print(
            c,
            "HTTP/1.1 200 OK\r\nX-Test: first\r\nx-test:   second\r\nContent-Length: "
            "%zu\r\nConnection: close\r\n\r\n%s",
            m_string_size(request),
            m_string_get_cstr(request));
    }
}

static void connection_handle(connection_t* c) {
    m_string_t request;
    char path[256] = "";
    char first;
    m_string_init(request);

    if(connection_read(c, &first, 1)) {
        bool ok = true;
        if(first == 0x04) {
            ok = connection_proxy_socks4(c);
        } else if(first == 0x05) {
            ok = connection_proxy_socks5(c);
        } else {
            m_string_push_back(request, first);
        }
        ok = ok && connection_read_headers(c, request);
        if(ok && m_string_start_with_str_p(request, "CONNECT ")) {
            m_string_set(c->server->proxied, request);
            connection_print(c, "HTTP/1.1 200 OK\r\nX-Proxy: yes\r\n\r\n");
            m_string_reset(request);
            ok = connection_read_headers(c, request);
        }
        if(ok && sscanf(m_string_get_cstr(request), "%*s %255s", path) == 1) {
            connection_respond(c, request, path);
        }
    }

    m_string_clear(request);
}

static plat_thread_result_t connection_thread(void* ctx) {
    connection_t* c = ctx;
    server_t* server = c->server;
    const int32_t active = atomic_fetch_add(&server->active, 1) + 1;
    int32_t max_active = atomic_load(&server->max_active);
    while(
        active > max_active &&
        !atomic_compare_exchange_weak(&server->max_active, &max_active, active)) {
    }

    WOLFSSL_CTX* ssl_ctx = NULL;
    bool ok = true;
    if(server->tls) {
        // wolfSSL doesn't avoid it. Only blocked on this thread, the client must never cause it.
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &set, NULL);
        ssl_ctx = wolfSSL_CTX_new(wolfTLS_server_method());
        wolfSSL_CTX_use_certificate_buffer(
            ssl_ctx,
            server_cert_der_2048,
            sizeof_server_cert_der_2048,
            WOLFSSL_FILETYPE_ASN1);
        wolfSSL_CTX_use_PrivateKey_buffer(
            ssl_ctx,
            server_key_der_2048,
            sizeof_server_key_der_2048,
            WOLFSSL_FILETYPE_ASN1);
        c->ssl = wolfSSL_new(ssl_ctx);
        wolfSSL_set_fd(c->ssl, c->fd);
        ok = wolfSSL_accept(c->ssl) == WOLFSSL_SUCCESS;
    }
    if(ok) connection_handle(c);

    if(server->tls) {
        wolfSSL_free(c->ssl);
        wolfSSL_CTX_free(ssl_ctx);
    }
    // Let the client close first, otherwise what it still has to read could be lost
    shutdown(c->fd, SHUT_WR);
    atomic_fetch_sub(&server->active, 1);
    close(c->fd);
    free(c);
    return 0;
}

static plat_thread_result_t server_thread(void* ctx) {
    server_t* server = ctx;
    thread_array_t threads;
    thread_array_init(threads);
    while(true) {
        const int fd = accept(server->listener, NULL, NULL);
        if(fd < 0) break;
        atomic_fetch_add(&server->connections, 1);
        if(atomic_load(&server->drops) > 0) {
            atomic_fetch_sub(&server->drops, 1);
            close(fd);
            continue;
        }
        connection_t* c = malloc(sizeof(connection_t));
        *c = (connection_t){.server = server, .fd = fd};
        thread_array_push_back(
            threads,
            plat_thread_start("connection", connection_thread, c, CONNECTION_STACK));
    }
    for each(plat_thread_t**, thread, thread_array_t, threads) {
        plat_thread_join(*thread, NULL, PLAT_TIMEOUT_FOREVER);
    }
    thread_array_clear(threads);
    return 0;
}

// Fixture

typedef struct {
    server_t server;
    net_t* net;
    // Last finished request
    int32_t done;
    net_error_t error;
    int32_t status;
    m_string_t message;
    m_string_t url;
    m_string_t body;
    size_t body_size;
    m_string_t header;
    bool has_proxy_header;
    int32_t from_redirect;
    // Received through callbacks
    int32_t progress;
    int64_t received;
    int64_t total;
    size_t data_size;
    bool data_ok;
    int32_t data_status;
} env_t;

static void env_init_tls(env_t* env, bool tls) {
    *env = (env_t){.data_ok = true};
    m_string_init(env->message);
    m_string_init(env->url);
    m_string_init(env->body);
    m_string_init(env->header);

    server_t* server = &env->server;
    server->tls = tls;
    m_string_init(server->proxied);
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    socklen_t addr_len = sizeof(addr);
    server->listener = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    plat_assert(server->listener >= 0);
    plat_assert(bind(server->listener, (struct sockaddr*)&addr, addr_len) == 0);
    plat_assert(listen(server->listener, 128) == 0);
    plat_assert(getsockname(server->listener, (struct sockaddr*)&addr, &addr_len) == 0);
    server->port = ntohs(addr.sin_port);

    env->net = net_init();
    server->thread = plat_thread_start("server", server_thread, server, PLAT_THREAD_STACK_DEFAULT);
}

static void env_init(env_t* env) {
    env_init_tls(env, false);
}

static void env_free(env_t* env) {
    net_free(env->net);
    atomic_store(&env->server.quit, true);
    shutdown(env->server.listener, SHUT_RDWR);
    plat_thread_join(env->server.thread, NULL, PLAT_TIMEOUT_FOREVER);
    close(env->server.listener);
    m_string_clear(env->server.proxied);
    m_string_clear(env->message);
    m_string_clear(env->url);
    m_string_clear(env->body);
    m_string_clear(env->header);
}

static void env_done(void* ctx, net_response_t* response) {
    env_t* env = ctx;
    env->done++;
    env->error = response->error;
    env->status = response->status;
    m_string_set(env->message, response->error_message);
    m_string_set(env->url, response->url);
    m_string_set_cstrn(
        env->body,
        m_bstring_get_cstr(response->body),
        m_bstring_size(response->body));
    env->body_size = m_bstring_size(response->body);
    const char* header = net_response_header(response, "X-TEST");
    m_string_set(env->header, header != NULL ? header : "");
    env->has_proxy_header = net_response_header(response, "X-Proxy") != NULL;
    env->from_redirect = net_response_header(response, "X-From") != NULL;
}

static void env_progress(void* ctx, int64_t received, int64_t total) {
    env_t* env = ctx;
    env->progress++;
    env->received = received;
    env->total = total;
}

static void env_data(net_request_t* request, void* ctx, const void* data, size_t size) {
    env_t* env = ctx;
    env->data_status = net_request_status(request);
    const uint8_t* bytes = data;
    for(size_t i = 0; i < size; i++) {
        if(bytes[i] != (uint8_t)(env->data_size + i)) env->data_ok = false;
    }
    env->data_size += size;
}

static const char* env_url(env_t* env, const char* path) {
    static char url[512];
    snprintf(
        url,
        sizeof(url),
        "%s://127.0.0.1:%d%s",
        env->server.tls ? "https" : "http",
        env->server.port,
        path);
    return url;
}

static net_request_t* env_submit(env_t* env, const char* path, net_request_params_t params) {
    if(params.url == NULL) params.url = env_url(env, path);
    params.done = env_done;
    params.ctx = env;
    return net_submit(env->net, &params);
}

static bool env_wait(env_t* env) {
    const plat_time_ms_t deadline = plat_time_get_mono_ms() + WAIT_MS;
    while(net_pending(env->net) > 0) {
        if(plat_time_get_mono_ms() > deadline) return false;
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    return true;
}

static bool env_fetch(env_t* env, const char* path, net_request_params_t params) {
    env_submit(env, path, params);
    return env_wait(env);
}

#define CHECK_CONTAINS(text, expected) CHECK(strstr(m_string_get_cstr(text), expected) != NULL)
#define CHECK_NOT_CONTAINS(text, unexpected) \
    CHECK(strstr(m_string_get_cstr(text), unexpected) == NULL)

// Requests and responses

TEST(get) {
    env_t env;
    env_init(&env);
    const net_header_t headers[] = {{"Accept", "text/plain"}, {"X-Empty", ""}};
    CHECK(env_fetch(
        &env,
        "/echo?q=a b",
        (net_request_params_t){.headers = headers, .headers_count = ARRAY_LEN(headers)}));
    CHECK_INT(env.done, 1);
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_INT(env.status, 200);
    CHECK_CONTAINS(env.body, "GET /echo?q=a%20b HTTP/1.1\r\n");
    CHECK_CONTAINS(env.body, "\r\nUser-Agent: " PLAT_APP_NAME "/" PLAT_APP_VERSION " libcurl/");
    CHECK_CONTAINS(env.body, "\r\nAccept: text/plain\r\n");
    CHECK_CONTAINS(env.body, "\r\nX-Empty:\r\n");
    CHECK_NOT_CONTAINS(env.body, "\r\nCookie:");
    CHECK_MSTR(env.header, "second");
    env_free(&env);
}

TEST(post) {
    env_t env;
    env_init(&env);
    const net_header_t headers[] = {
        {"Content-Type", "application/json"},
        {"User-Agent", "custom"},
    };
    CHECK(env_fetch(
        &env,
        "/echo",
        (net_request_params_t){
            .method = NET_METHOD_POST,
            .headers = headers,
            .headers_count = ARRAY_LEN(headers),
            .body = "{\"a\": 1}",
            .body_size = 8,
        }));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_CONTAINS(env.body, "POST /echo HTTP/1.1\r\n");
    CHECK_CONTAINS(env.body, "\r\nContent-Type: application/json\r\n");
    CHECK_CONTAINS(env.body, "\r\nUser-Agent: custom\r\n");
    CHECK_CONTAINS(env.body, "\r\n\r\n{\"a\": 1}");

    CHECK(env_fetch(&env, "/echo", (net_request_params_t){.method = NET_METHOD_POST}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_CONTAINS(env.body, "\r\nContent-Length: 0\r\n");
    env_free(&env);
}

TEST(header_injection) {
    env_t env;
    env_init(&env);
    cookie_dict_t cookies;
    cookie_dict_init(cookies);
    m_string_t key, value;
    m_string_init_set(key, "bad");
    m_string_init_set(value, "1\r\nX-Injected: cookie");
    cookie_dict_set_at(cookies, key, value);
    const net_header_t headers[] = {{"X-Bad", "1\r\nX-Injected: header"}};
    CHECK(env_fetch(
        &env,
        "/echo\r\nX-Injected: url",
        (net_request_params_t){.headers = headers, .headers_count = 1, .cookies = &cookies}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_NOT_CONTAINS(env.body, "\r\nX-Injected");
    m_string_clear(key);
    m_string_clear(value);
    cookie_dict_clear(cookies);
    env_free(&env);
}

TEST(url_escape) {
    m_string_t escaped;
    m_string_init(escaped);
    net_url_escape(escaped, "https://a.b/c d/%20?x=[1]&y=\"\xC3\xA9\"#z");
    CHECK_MSTR(escaped, "https://a.b/c%20d/%20?x=[1]&y=%22%C3%A9%22#z");
    m_string_clear(escaped);
}

TEST(error_status_is_not_retried) {
    env_t env;
    env_init(&env);
    CHECK(env_fetch(&env, "/missing", (net_request_params_t){.attempts = 3}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_INT(env.status, 404);
    CHECK_MSTR(env.body, "nope");
    CHECK_INT(env.server.connections, 1);
    env_free(&env);
}

TEST(redirects) {
    env_t env;
    env_init(&env);
    CHECK(env_fetch(&env, "/redirect", (net_request_params_t){}));
    CHECK_INT(env.status, 200);
    CHECK_CONTAINS(env.body, "GET /echo ");
    CHECK_NOT_CONTAINS(env.body, "moved");
    CHECK_STR(m_string_get_cstr(env.url), env_url(&env, "/echo"));
    // Only headers from the last response
    CHECK(!env.from_redirect);

    CHECK(env_fetch(&env, "/redirect", (net_request_params_t){.no_redirects = true}));
    CHECK_INT(env.status, 302);
    CHECK_MSTR(env.body, "moved");
    CHECK(env.from_redirect);
    env_free(&env);
}

TEST(cookies_stay_on_host) {
    env_t env;
    env_init(&env);
    cookie_dict_t cookies;
    cookie_dict_init(cookies);
    m_string_t key, value;
    m_string_init_set(key, "xf_user");
    m_string_init_set(value, "1%2Cabc=");
    cookie_dict_set_at(cookies, key, value);

    CHECK(env_fetch(&env, "/echo", (net_request_params_t){.cookies = &cookies}));
    CHECK_CONTAINS(env.body, "\r\nCookie: xf_user=1%2Cabc=\r\n");
    CHECK(env_fetch(&env, "/redirect", (net_request_params_t){.cookies = &cookies}));
    CHECK_CONTAINS(env.body, "\r\nCookie: xf_user=1%2Cabc=\r\n");
    CHECK(env_fetch(&env, "/redirect-other", (net_request_params_t){.cookies = &cookies}));
    CHECK_INT(env.status, 200);
    CHECK_NOT_CONTAINS(env.body, "xf_user");
    m_string_clear(key);
    m_string_clear(value);
    cookie_dict_clear(cookies);
    env_free(&env);
}

// Failures

TEST(retries) {
    env_t env;
    env_init(&env);
    atomic_store(&env.server.drops, 2);
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){.attempts = 3}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_INT(env.status, 200);
    CHECK_MSTR(env.message, "");
    CHECK_INT(env.server.connections, 3);

    atomic_store(&env.server.drops, 2);
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){.attempts = 2}));
    CHECK_INT(env.error, NET_ERROR_OTHER);
    CHECK(!m_string_empty_p(env.message));
    CHECK_INT(env.done, 2);

    // Default from the config
    net_configure(env.net, &(net_config_t){.timeout = 5, .attempts = 2});
    atomic_store(&env.server.drops, 1);
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    env_free(&env);
}

TEST(partial_response) {
    env_t env;
    env_init(&env);
    CHECK(env_fetch(&env, "/partial", (net_request_params_t){.attempts = 2}));
    CHECK_INT(env.error, NET_ERROR_OTHER);
    // Not from both attempts
    CHECK_MSTR(env.body, "partial");
    CHECK_INT(env.server.connections, 2);
    env_free(&env);
}

TEST(errors) {
    env_t env;
    env_init(&env);
    CHECK(env_fetch(&env, "/hang", (net_request_params_t){.timeout = 1}));
    CHECK_INT(env.error, NET_ERROR_TIMEOUT);
    // Reserved, never exists
    CHECK(env_fetch(&env, NULL, (net_request_params_t){.url = "http://nothing.invalid/"}));
    CHECK_INT(env.error, NET_ERROR_RESOLVE);
    CHECK(env_fetch(&env, NULL, (net_request_params_t){.url = "http://127.0.0.1:1/"}));
    CHECK_INT(env.error, NET_ERROR_CONNECT);
    CHECK(env_fetch(&env, NULL, (net_request_params_t){.url = "file:///etc/hostname"}));
    CHECK_INT(env.error, NET_ERROR_OTHER);
    CHECK_MSTR(env.body, "");
    env_free(&env);
}

TEST(tls) {
    env_t env;
    env_init_tls(&env, true);
    // Signed by a test certificate
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){}));
    CHECK_INT(env.error, NET_ERROR_TLS);
    CHECK_MSTR(env.body, "");
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){.insecure_ssl = true}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_CONTAINS(env.body, "GET /echo ");
    // Doesn't stay disabled for others
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){}));
    CHECK_INT(env.error, NET_ERROR_TLS);

    net_configure(env.net, &(net_config_t){.timeout = 5, .insecure_ssl = true});
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    env_free(&env);
}

TEST(ca_bundle) {
    wolfSSL_Init();
    WOLFSSL_CTX* ctx = wolfSSL_CTX_new(wolfTLS_client_method());
    CHECK_INT(
        wolfSSL_CTX_load_verify_buffer(
            ctx,
            net_ca_bundle,
            (long)net_ca_bundle_size,
            WOLFSSL_FILETYPE_PEM),
        WOLFSSL_SUCCESS);
    wolfSSL_CTX_free(ctx);
    wolfSSL_Cleanup();
}

TEST(response_msgbox) {
    net_response_t response = {.error = NET_ERROR_CONNECT};
    m_string_init_set(response.error_message, "Some reason");
    m_string_init_set(response.url, "https://example.com/");
    msgbox_t* msgbox = net_response_msgbox(&response);
    CHECK_INT(msgbox->level, MSGBOX_LEVEL_WARN);
    CHECK_MSTR(msgbox->title, "Connection error");
    CHECK_CONTAINS(msgbox->message, "\nSome reason\n");
    CHECK_CONTAINS(msgbox->more, "https://example.com/");
    msgbox_free(msgbox);
    m_string_clear(response.error_message);
    m_string_clear(response.url);
}

// Response modes

TEST(memory_progress) {
    env_t env;
    env_init(&env);
    CHECK(env_fetch(&env, "/big", (net_request_params_t){.progress = env_progress}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_INT(env.body_size, BIG_SIZE);
    CHECK(env.progress > 0);
    CHECK_INT(env.received, BIG_SIZE);
    CHECK_INT(env.total, BIG_SIZE);
    env_free(&env);
}

TEST(data) {
    env_t env;
    env_init(&env);
    CHECK(env_fetch(&env, "/big", (net_request_params_t){.data = env_data}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_INT(env.data_size, BIG_SIZE);
    CHECK(env.data_ok);
    CHECK_INT(env.body_size, 0);
    CHECK_INT(env.data_status, 200);
    CHECK(env_fetch(&env, "/missing", (net_request_params_t){.data = env_data}));
    CHECK_INT(env.data_status, 404);

    // Can't start over with data that was already passed on
    const int32_t connections = env.server.connections;
    CHECK(env_fetch(&env, "/partial", (net_request_params_t){.data = env_data, .attempts = 3}));
    CHECK_INT(env.error, NET_ERROR_OTHER);
    CHECK_INT(env.server.connections, connections + 1);
    env_free(&env);
}

TEST(file) {
    env_t env;
    env_init(&env);
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "download");

    CHECK(env_fetch(&env, "/big", (net_request_params_t){.file = path}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_MSTR(env.body, "");
    m_bstring_t bytes;
    m_bstring_init(bytes);
    CHECK(plat_path_read_bytes(path, bytes));
    CHECK_INT(m_bstring_size(bytes), BIG_SIZE);
    CHECK_INT(((const uint8_t*)m_bstring_get_cstr(bytes))[BIG_SIZE - 1], 0xFF);
    m_bstring_clear(bytes);

    // Starts over when retrying
    atomic_store(&env.server.drops, 1);
    CHECK(env_fetch(&env, "/missing", (net_request_params_t){.file = path, .attempts = 2}));
    m_string_t text;
    m_string_init(text);
    CHECK(plat_path_read_text(path, text));
    CHECK_MSTR(text, "nope");
    m_string_clear(text);

    // Doesn't leave a broken file behind
    CHECK(env_fetch(&env, "/partial", (net_request_params_t){.file = path}));
    CHECK_INT(env.error, NET_ERROR_OTHER);
    CHECK(!plat_path_is_file(path));

    plat_path_join(path, "missing/dir");
    CHECK(env_fetch(&env, "/big", (net_request_params_t){.file = path, .attempts = 3}));
    CHECK_INT(env.error, NET_ERROR_FILE);

    plat_path_free(path);
    test_temp_dir_free(dir);
    env_free(&env);
}

TEST(file_kept_if_never_started) {
    env_t env;
    env_init(&env);
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "existing");
    CHECK(plat_path_write_raw(path, "old", 3));

    net_limit_t* limit = net_limit_add(env.net, 1, 0);
    net_request_t* blocker = env_submit(&env, "/hang", (net_request_params_t){.limits = {limit}});
    net_request_t* request = env_submit(
        &env,
        "/echo",
        (net_request_params_t){.file = path, .limits = {limit}});
    net_cancel(request);
    const plat_time_ms_t deadline = plat_time_get_mono_ms() + WAIT_MS;
    while(env.done == 0 && plat_time_get_mono_ms() < deadline) {
        plat_run_tick();
    }
    CHECK_INT(env.error, NET_ERROR_CANCELLED);
    CHECK(plat_path_is_file(path));
    net_cancel(blocker);
    CHECK(env_wait(&env));

    plat_path_free(path);
    test_temp_dir_free(dir);
    env_free(&env);
}

// Cancelling

TEST(cancel_running) {
    env_t env;
    env_init(&env);
    net_request_t* request = env_submit(&env, "/hang", (net_request_params_t){.attempts = 5});
    const plat_time_ms_t deadline = plat_time_get_mono_ms() + WAIT_MS;
    while(atomic_load(&env.server.active) == 0 && plat_time_get_mono_ms() < deadline) {
        plat_time_sleep_ms(1);
    }
    net_cancel(request);
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 1);
    CHECK_INT(env.error, NET_ERROR_CANCELLED);
    CHECK_INT(env.server.connections, 1);
    env_free(&env);
}

TEST(cancel_finished_before_delivery) {
    env_t env;
    env_init(&env);
    net_request_t* request = env_submit(&env, "/echo", (net_request_params_t){});
    // Long enough to finish, and if it doesn't then the result is the same
    plat_time_sleep_ms(100);
    net_cancel(request);
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 1);
    CHECK_INT(env.error, NET_ERROR_CANCELLED);
    env_free(&env);
}

static void env_data_cancel(net_request_t* request, void* ctx, const void* data, size_t size) {
    UNUSED(data);
    env_t* env = ctx;
    env->data_size += size;
    net_cancel(request);
}

TEST(cancel_from_data) {
    env_t env;
    env_init(&env);
    env_submit(&env, "/big", (net_request_params_t){.data = env_data_cancel});
    CHECK(env_wait(&env));
    CHECK_INT(env.error, NET_ERROR_CANCELLED);
    CHECK(env.data_size < BIG_SIZE);
    env_free(&env);
}

typedef struct {
    env_t* env;
    int32_t done;
    int32_t cancelled;
} resubmit_t;

static void resubmit_done(void* ctx, net_response_t* response) {
    resubmit_t* state = ctx;
    state->done++;
    if(response->error == NET_ERROR_CANCELLED) state->cancelled++;
}

static void resubmit(void* ctx) {
    resubmit_t* state = ctx;
    net_submit(
        state->env->net,
        &(net_request_params_t){.url = "http://127.0.0.1:1/", .done = resubmit_done, .ctx = state});
}

TEST(free_cancels_everything) {
    env_t env;
    env_init(&env);
    net_limit_t* limit = net_limit_add(env.net, 2, 0);
    for(int32_t i = 0; i < 10; i++) {
        env_submit(&env, "/hang", (net_request_params_t){.limits = {limit}});
    }
    // Other callbacks that were already queued don't know about it
    resubmit_t state = {.env = &env};
    plat_run_soon(resubmit, &state);
    env_free(&env);
    CHECK_INT(env.done, 10);
    CHECK_INT(env.error, NET_ERROR_CANCELLED);
    CHECK_INT(state.done, 1);
    CHECK_INT(state.cancelled, 1);
}

// Limits

TEST(limit_active) {
    env_t env;
    env_init(&env);
    net_limit_t* limit = net_limit_add(env.net, 2, 0);
    for(int32_t i = 0; i < 10; i++) {
        env_submit(&env, "/slow", (net_request_params_t){.limits = {limit}});
    }
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 10);
    CHECK_INT(env.server.max_active, 2);

    // Others are not affected
    net_limit_set(limit, 1, 0);
    atomic_store(&env.server.max_active, 0);
    env_submit(&env, "/slow", (net_request_params_t){.limits = {limit}});
    env_submit(&env, "/slow", (net_request_params_t){.limits = {limit}});
    env_submit(&env, "/slow", (net_request_params_t){});
    env_submit(&env, "/slow", (net_request_params_t){});
    CHECK(env_wait(&env));
    CHECK_INT(env.server.max_active, 3);
    env_free(&env);
}

TEST(limit_interval) {
    env_t env;
    env_init(&env);
    net_limit_t* limit = net_limit_add(env.net, 0, 100);
    const plat_time_ms_t start = plat_time_get_mono_ms();
    for(int32_t i = 0; i < 4; i++) {
        env_submit(&env, "/echo", (net_request_params_t){.limits = {limit}});
    }
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 4);
    CHECK(plat_time_get_mono_ms() - start >= 300);
    env_free(&env);
}

TEST(limit_several) {
    env_t env;
    env_init(&env);
    net_limit_t* wide = net_limit_add(env.net, 3, 0);
    net_limit_t* narrow = net_limit_add(env.net, 1, 0);
    for(int32_t i = 0; i < 4; i++) {
        env_submit(&env, "/slow", (net_request_params_t){.limits = {wide, narrow}});
    }
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 4);
    CHECK_INT(env.server.max_active, 1);

    // Still counted in the wide one
    atomic_store(&env.server.max_active, 0);
    for(int32_t i = 0; i < 4; i++) {
        env_submit(&env, "/slow", (net_request_params_t){.limits = {narrow, wide}});
        env_submit(&env, "/slow", (net_request_params_t){.limits = {wide}});
    }
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 12);
    CHECK_INT(env.server.max_active, 3);
    env_free(&env);
}

TEST(limit_first) {
    env_t env;
    env_init(&env);
    net_limit_t* limit = net_limit_add(env.net, 1, 0);
    env_submit(&env, "/slow", (net_request_params_t){.limits = {limit}});
    for(int32_t i = 0; i < 3; i++) {
        env_submit(&env, "/other", (net_request_params_t){.limits = {limit}});
    }
    env_submit(&env, "/first", (net_request_params_t){.limits = {limit}, .first = true});
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 5);
    CHECK(m_string_end_with_str_p(env.url, "/other"));
    env_free(&env);
}

TEST(many) {
    env_t env;
    env_init(&env);
    for(int32_t i = 0; i < 300; i++) {
        env_submit(&env, "/echo", (net_request_params_t){.attempts = 3});
    }
    CHECK(env_wait(&env));
    CHECK_INT(env.done, 300);
    CHECK_INT(env.error, NET_ERROR_NONE);
    env_free(&env);
}

// Proxies

static void env_proxy(env_t* env, net_proxy_t proxy, const char* username, const char* password) {
    net_configure(
        env->net,
        &(net_config_t){
            .proxy = proxy,
            .proxy_host = "127.0.0.1",
            .proxy_port = env->server.port,
            .proxy_username = username,
            .proxy_password = password,
            .timeout = 5,
        });
}

TEST(proxy_socks4) {
    env_t env;
    env_init(&env);
    env_proxy(&env, NET_PROXY_SOCKS4, "user", NULL);
    CHECK(env_fetch(&env, NULL, (net_request_params_t){.url = "http://localhost/echo"}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_MSTR(env.server.proxied, "socks4 user 127.0.0.1");
    CHECK_CONTAINS(env.body, "\r\nHost: localhost\r\n");
    env_free(&env);
}

TEST(proxy_socks5) {
    env_t env;
    env_init(&env);
    // Hostname doesn't exist, so it can't have been resolved locally
    env_proxy(&env, NET_PROXY_SOCKS5, "user", "pass:word");
    CHECK(env_fetch(&env, NULL, (net_request_params_t){.url = "http://nothing.invalid/echo"}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_MSTR(env.server.proxied, "socks5 user:pass:word nothing.invalid");

    env_proxy(&env, NET_PROXY_SOCKS5, "", "");
    CHECK(env_fetch(&env, NULL, (net_request_params_t){.url = "http://nothing.invalid/echo"}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_MSTR(env.server.proxied, "socks5 : nothing.invalid");
    env_free(&env);
}

TEST(proxy_http) {
    env_t env;
    env_init(&env);
    env_proxy(&env, NET_PROXY_HTTP, "user", "pass");
    CHECK(env_fetch(&env, NULL, (net_request_params_t){.url = "http://nothing.invalid/echo"}));
    CHECK_INT(env.error, NET_ERROR_NONE);
    CHECK_CONTAINS(env.server.proxied, "CONNECT nothing.invalid:80 ");
    CHECK_CONTAINS(env.server.proxied, "\r\nProxy-Authorization: Basic dXNlcjpwYXNz\r\n");
    CHECK_NOT_CONTAINS(env.body, "Proxy-Authorization");
    CHECK(!env.has_proxy_header);
    env_free(&env);
}

TEST(proxy_is_never_bypassed) {
    env_t env;
    env_init(&env);
    setenv("no_proxy", "*", true);
    env_proxy(&env, NET_PROXY_HTTP, NULL, NULL);
    const bool finished = env_fetch(&env, "/echo", (net_request_params_t){});
    unsetenv("no_proxy");
    CHECK(finished);
    CHECK_CONTAINS(env.server.proxied, "CONNECT 127.0.0.1:");

    const int32_t connections = env.server.connections;
    net_configure(env.net, &(net_config_t){.proxy = NET_PROXY_SOCKS5, .proxy_port = 1});
    CHECK(env_fetch(&env, "/echo", (net_request_params_t){}));
    CHECK_INT(env.error, NET_ERROR_CONNECT);
    CHECK_INT(env.server.connections, connections);
    env_free(&env);
}

TEST(proxy_from_environment_is_ignored) {
    env_t env;
    env_init(&env);
    setenv("http_proxy", "http://127.0.0.1:1", true);
    const bool finished = env_fetch(&env, "/echo", (net_request_params_t){});
    unsetenv("http_proxy");
    CHECK(finished);
    CHECK_INT(env.error, NET_ERROR_NONE);
    env_free(&env);
}
