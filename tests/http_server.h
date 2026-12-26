#pragma once

#include "test.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <unistd.h>

// Plain HTTP on localhost that answers one connection at a time with a handler, closing each
// connection after the response. Status 0 sends the body as the whole raw response.
typedef int32_t (*http_server_handler_t)(void* ctx, const char* path, m_string_ptr body);

M_ARRAY_DEF(http_server_thread_array, plat_thread_t*, M_PTR_OPLIST)
#define M_OPL_http_server_thread_array_t() M_ARRAY_OPLIST(http_server_thread_array, M_PTR_OPLIST)

typedef struct {
    int listener;
    int32_t port;
    http_server_handler_t handler;
    void* ctx;
    plat_mutex_t* mutex;
    // Paths requested so far, newline separated
    m_string_t requests;
    // Request lines and headers of all requests so far
    m_string_t heads;
    // Of the request being handled
    const char* head;
    // Bytes the handler can set to send after the body, which can't hold them
    const void* raw;
    size_t raw_size;
    // Set before any request to answer connections at once, each after waiting this long
    int32_t concurrent_delay_ms;
    atomic_int active;
    atomic_int max_active;
    plat_thread_t* thread;
} http_server_t;

typedef struct {
    http_server_t* server;
    int fd;
} http_server_connection_t;

static void http_server_serve(http_server_t* server, int fd) {
    char request[4096];
    size_t size = 0;
    while(size < sizeof(request) - 1) {
        const ssize_t got = read(fd, request + size, sizeof(request) - 1 - size);
        if(got <= 0) break;
        size += (size_t)got;
        request[size] = '\0';
        if(strstr(request, "\r\n\r\n") != NULL) break;
    }
    request[size] = '\0';
    char path[2048] = "";
    sscanf(request, "%*s %2047s", path);

    m_string_t body;
    m_string_init(body);
    plat_mutex_acquire(server->mutex, PLAT_TIMEOUT_FOREVER);
    m_string_cat_printf(server->requests, "%s\n", path);
    m_string_cat_cstr(server->heads, request);
    server->head = request;
    const int32_t status = server->handler(server->ctx, path, body);
    server->head = NULL;
    plat_mutex_release(server->mutex);

    m_string_t response;
    if(status == 0) {
        m_string_init_set(response, body);
    } else {
        m_string_init_printf(
            response,
            "HTTP/1.1 %d Status\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
            status,
            m_string_size(body),
            m_string_get_cstr(body));
    }
    ssize_t written = write(fd, m_string_get_cstr(response), m_string_size(response));
    if(server->raw != NULL) {
        written = write(fd, server->raw, server->raw_size);
        server->raw = NULL;
    }
    UNUSED(written);
    m_string_clear(response);
    m_string_clear(body);
}

static void http_server_close(int fd) {
    shutdown(fd, SHUT_WR);
    close(fd);
}

static plat_thread_result_t http_server_connection_thread(void* ctx) {
    http_server_connection_t* connection = ctx;
    http_server_t* server = connection->server;
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    const int32_t active = atomic_fetch_add(&server->active, 1) + 1;
    int32_t max_active = atomic_load(&server->max_active);
    while(
        active > max_active &&
        !atomic_compare_exchange_weak(&server->max_active, &max_active, active)) {
    }
    plat_time_sleep_ms(server->concurrent_delay_ms);
    http_server_serve(server, connection->fd);
    // Before the client can see the end and start another
    atomic_fetch_sub(&server->active, 1);
    http_server_close(connection->fd);
    free(connection);
    return 0;
}

static plat_thread_result_t http_server_thread(void* ctx) {
    http_server_t* server = ctx;
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    http_server_thread_array_t threads;
    http_server_thread_array_init(threads);
    while(true) {
        const int fd = accept(server->listener, NULL, NULL);
        if(fd < 0) break;
        if(server->concurrent_delay_ms <= 0) {
            http_server_serve(server, fd);
            http_server_close(fd);
            continue;
        }
        http_server_connection_t* connection = malloc(sizeof(http_server_connection_t));
        *connection = (http_server_connection_t){.server = server, .fd = fd};
        http_server_thread_array_push_back(
            threads,
            plat_thread_start(
                "http_connection",
                http_server_connection_thread,
                connection,
                1024 * 1024));
    }
    for each(plat_thread_t**, thread, http_server_thread_array_t, threads) {
        plat_thread_join(*thread, NULL, PLAT_TIMEOUT_FOREVER);
    }
    http_server_thread_array_clear(threads);
    return 0;
}

static inline void http_server_init(
    http_server_t* server,
    http_server_handler_t handler,
    void* ctx) {
    server->handler = handler;
    server->ctx = ctx;
    server->head = NULL;
    server->raw = NULL;
    server->concurrent_delay_ms = 0;
    atomic_init(&server->active, 0);
    atomic_init(&server->max_active, 0);
    server->mutex = plat_mutex_alloc(PLAT_MUTEX_TYPE_NORMAL);
    m_string_init(server->requests);
    m_string_init(server->heads);
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
        .sin_port = 0,
    };
    socklen_t addr_len = sizeof(addr);
    server->listener = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    plat_assert(server->listener >= 0);
    plat_assert(bind(server->listener, (struct sockaddr*)&addr, addr_len) == 0);
    plat_assert(listen(server->listener, 128) == 0);
    plat_assert(getsockname(server->listener, (struct sockaddr*)&addr, &addr_len) == 0);
    server->port = ntohs(addr.sin_port);
    server->thread = plat_thread_start("http_server", http_server_thread, server, 1024 * 1024);
}

static inline void http_server_free(http_server_t* server) {
    shutdown(server->listener, SHUT_RDWR);
    plat_thread_join(server->thread, NULL, PLAT_TIMEOUT_FOREVER);
    close(server->listener);
    m_string_clear(server->requests);
    m_string_clear(server->heads);
    plat_mutex_free(server->mutex);
}
