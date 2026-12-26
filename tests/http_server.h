#pragma once

#include "test.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

// Plain HTTP on localhost that answers one connection at a time with a handler, closing each
// connection after the response. Status 0 sends the body as the whole raw response.
typedef int32_t (*http_server_handler_t)(void* ctx, const char* path, m_string_ptr body);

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
    plat_thread_t* thread;
} http_server_t;

static plat_thread_result_t http_server_thread(void* ctx) {
    http_server_t* server = ctx;
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    while(true) {
        const int fd = accept(server->listener, NULL, NULL);
        if(fd < 0) break;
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
        shutdown(fd, SHUT_WR);
        close(fd);
        m_string_clear(response);
        m_string_clear(body);
    }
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
