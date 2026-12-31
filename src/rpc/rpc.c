#include "rpc.h"

#include <stdatomic.h>
#include <string.h>
#include <strings.h>

#define PFX "Rpc"

#define RPC_THREAD_STACK (256 * 1024)
// How often the server thread checks whether it should stop
#define RPC_POLL_MS      (100)
#define RPC_IO_TIMEOUT   (5000)
#define RPC_MAX_HEADERS  (16 * 1024)
#define RPC_MAX_BODY     (4 * 1024 * 1024)

static const char* const rpc_extension_schemes[] = {
    "moz-extension://",
    "chrome-extension://",
    "safari-web-extension://",
};

static const char* const rpc_web_origins[] = {
    "https://f95zone.to",
    "https://www.f95zone.to",
};

struct rpc_t {
    plat_socket_t* listener;
    plat_thread_t* thread;
    atomic_bool quit;
    rpc_handler_t handler;
    void* ctx;
};

// Shared by the server thread and the main thread, whoever is last frees it
typedef struct {
    rpc_request_t request;
    rpc_handler_t handler;
    void* ctx;
    atomic_int refs;
    atomic_bool cancelled;
    plat_semaphore_t* done;
} rpc_job_t;

typedef struct {
    m_string_t method;
    m_string_t path;
    m_string_t origin;
    bool has_origin;
    bool private_network;
    m_bstring_t body;
} rpc_parsed_t;

bool rpc_origin_allowed(const char* origin) {
    if(origin == NULL || origin[0] == '\0') return true;
    for(size_t i = 0; i < ARRAY_LEN(rpc_extension_schemes); i++) {
        if(strncmp(origin, rpc_extension_schemes[i], strlen(rpc_extension_schemes[i])) == 0) {
            return true;
        }
    }
    for(size_t i = 0; i < ARRAY_LEN(rpc_web_origins); i++) {
        if(strcmp(origin, rpc_web_origins[i]) == 0) return true;
    }
    return false;
}

static const char* rpc_status_text(int32_t status) {
    switch(status) {
    case 200:
        return "OK";
    case 400:
        return "Bad Request";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 413:
        return "Payload Too Large";
    case 501:
        return "Not Implemented";
    default:
        return "Internal Server Error";
    }
}

static void rpc_job_unref(rpc_job_t* job) {
    if(atomic_fetch_sub(&job->refs, 1) != 1) return;
    m_bstring_clear(job->request.response);
    plat_semaphore_free(job->done);
    free(job);
}

static void rpc_job_run(void* ctx) {
    rpc_job_t* job = ctx;
    if(!atomic_load(&job->cancelled)) {
        job->handler(job->ctx, &job->request);
    }
    plat_semaphore_give(job->done);
    rpc_job_unref(job);
}

static void rpc_send(
    plat_socket_t* client,
    const rpc_parsed_t* parsed,
    int32_t status,
    const char* status_text,
    const char* headers,
    const void* body,
    size_t body_size) {
    m_string_t head;
    m_string_init_printf(head, "HTTP/1.0 %d %s\r\n", status, status_text);
    if(parsed != NULL && parsed->has_origin) {
        m_string_cat_printf(
            head,
            "Access-Control-Allow-Origin: %s\r\nVary: Origin\r\n",
            m_string_get_cstr(parsed->origin));
    }
    m_string_cat_cstr(head, headers);
    m_string_cat_printf(head, "Content-Length: %zu\r\nConnection: close\r\n\r\n", body_size);
    if(plat_socket_send(client, m_string_get_cstr(head), m_string_size(head), RPC_IO_TIMEOUT) &&
       body_size > 0) {
        plat_socket_send(client, body, body_size, RPC_IO_TIMEOUT);
    }
    m_string_clear(head);
}

static void rpc_send_text(
    plat_socket_t* client,
    const rpc_parsed_t* parsed,
    int32_t status,
    const char* text) {
    rpc_send(
        client,
        parsed,
        status,
        rpc_status_text(status),
        "Content-Type: text/plain\r\n",
        text,
        strlen(text));
}

static const char* rpc_header_value(const char* line, const char* name) {
    const size_t len = strlen(name);
    if(strncasecmp(line, name, len) != 0 || line[len] != ':') return NULL;
    const char* value = line + len + 1;
    while(*value == ' ' || *value == '\t')
        value++;
    return value;
}

// memmem() isn't everywhere
static const char* rpc_find(const char* bytes, size_t size, const char* needle) {
    const size_t len = strlen(needle);
    for(size_t i = 0; i + len <= size; i++) {
        if(memcmp(bytes + i, needle, len) == 0) return bytes + i;
    }
    return NULL;
}

// Reads the request line, the headers this server cares about and the body
static int32_t rpc_read(plat_socket_t* client, rpc_parsed_t* parsed) {
    m_bstring_t data;
    m_bstring_init(data);
    char buffer[4096];
    const char* bytes = NULL;
    const char* headers_end = NULL;
    while(headers_end == NULL) {
        const int64_t received = plat_socket_recv(client, buffer, sizeof(buffer), RPC_IO_TIMEOUT);
        if(received <= 0 || m_bstring_size(data) > RPC_MAX_HEADERS) {
            m_bstring_clear(data);
            return 400;
        }
        m_bstring_push_back_bytes(data, (size_t)received, buffer);
        bytes = (const char*)m_bstring_view(data, 0, m_bstring_size(data));
        headers_end = rpc_find(bytes, m_bstring_size(data), "\r\n\r\n");
    }

    int32_t status = 0;
    size_t content_length = 0;
    m_string_t line;
    m_string_init(line);
    const char* start = bytes;
    for(bool first = true; start < headers_end + 2 && status == 0; first = false) {
        const char* eol = rpc_find(start, (size_t)(headers_end + 2 - start), "\r\n");
        m_string_set_cstrn(line, start, (size_t)(eol - start));
        start = eol + 2;
        const char* text = m_string_get_cstr(line);
        if(first) {
            const char* space = strchr(text, ' ');
            const char* space2 = space != NULL ? strchr(space + 1, ' ') : NULL;
            if(space2 == NULL) {
                status = 400;
            } else {
                m_string_set_cstrn(parsed->method, text, (size_t)(space - text));
                m_string_set_cstrn(parsed->path, space + 1, (size_t)(space2 - space - 1));
            }
            continue;
        }
        const char* value;
        if((value = rpc_header_value(text, "Origin")) != NULL) {
            m_string_set_cstr(parsed->origin, value);
            parsed->has_origin = true;
        } else if((value = rpc_header_value(text, "Content-Length")) != NULL) {
            char* end;
            const unsigned long long length = strtoull(value, &end, 10);
            if(end == value) {
                status = 400;
            } else if(length > RPC_MAX_BODY) {
                status = 413;
            } else {
                content_length = (size_t)length;
            }
        } else if((value = rpc_header_value(text, "Access-Control-Request-Private-Network")) != NULL) {
            parsed->private_network = strcmp(value, "true") == 0;
        }
    }
    m_string_clear(line);

    if(status == 0) {
        const size_t extra = (size_t)(bytes + m_bstring_size(data) - (headers_end + 4));
        m_bstring_push_back_bytes(parsed->body, MIN(extra, content_length), headers_end + 4);
        while(m_bstring_size(parsed->body) < content_length) {
            const size_t left = content_length - m_bstring_size(parsed->body);
            const int64_t received = plat_socket_recv(
                client,
                buffer,
                MIN(left, sizeof(buffer)),
                RPC_IO_TIMEOUT);
            if(received <= 0) {
                status = 400;
                break;
            }
            m_bstring_push_back_bytes(parsed->body, (size_t)received, buffer);
        }
    }
    m_bstring_clear(data);
    return status;
}

static void rpc_serve(rpc_t* rpc, plat_socket_t* client) {
    rpc_parsed_t parsed;
    m_string_init(parsed.method);
    m_string_init(parsed.path);
    m_string_init(parsed.origin);
    parsed.has_origin = false;
    parsed.private_network = false;
    m_bstring_init(parsed.body);

    const int32_t error = rpc_read(client, &parsed);
    const bool get = m_string_equal_cstr_p(parsed.method, "GET");
    const bool post = m_string_equal_cstr_p(parsed.method, "POST");
    const bool options = m_string_equal_cstr_p(parsed.method, "OPTIONS");
    PLAT_LOG_T(
        PFX,
        "%s %s from '%s'",
        m_string_get_cstr(parsed.method),
        m_string_get_cstr(parsed.path),
        m_string_get_cstr(parsed.origin));

    if(error != 0) {
        rpc_send_text(client, NULL, error, rpc_status_text(error));
    } else if(!get && !post && !options) {
        // Like Python's BaseHTTPRequestHandler, before the origin check
        rpc_send_text(client, NULL, 501, "Unsupported method");
    } else if(!rpc_origin_allowed(m_string_get_cstr(parsed.origin))) {
        // Python doesn't send CORS headers when denying
        rpc_send_text(client, NULL, 403, "Origin not allowed");
    } else if(options) {
        rpc_send(
            client,
            &parsed,
            200,
            "ok",
            parsed.private_network ?
                "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
                "Access-Control-Allow-Headers: X-Requested-With, Content-Type\r\n"
                "Access-Control-Allow-Private-Network: true\r\n" :
                "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
                "Access-Control-Allow-Headers: X-Requested-With, Content-Type\r\n",
            NULL,
            0);
    } else {
        rpc_job_t* job = malloc(sizeof(rpc_job_t));
        job->request = (rpc_request_t){
            .method = get ? RPC_METHOD_GET : RPC_METHOD_POST,
            .path = m_string_get_cstr(parsed.path),
            .body = m_bstring_empty_p(parsed.body) ?
                        "" :
                        (const char*)m_bstring_view(parsed.body, 0, m_bstring_size(parsed.body)),
            .body_size = m_bstring_size(parsed.body),
            .status = 200,
        };
        m_bstring_init(job->request.response);
        job->handler = rpc->handler;
        job->ctx = rpc->ctx;
        atomic_init(&job->refs, 2);
        atomic_init(&job->cancelled, false);
        job->done = plat_semaphore_alloc(1, 0);
        plat_run_soon(rpc_job_run, job);

        bool handled = false;
        while(!handled && !atomic_load(&rpc->quit)) {
            handled = plat_semaphore_take(job->done, RPC_POLL_MS);
        }
        if(handled) {
            const rpc_request_t* request = &job->request;
            m_string_t headers;
            m_string_init_printf(
                headers,
                "Content-Type: %s\r\n",
                request->content_type != NULL ? request->content_type :
                                                "application/octet-stream");
            if(request->cache_control != NULL) {
                m_string_cat_printf(headers, "Cache-Control: %s\r\n", request->cache_control);
            }
            const size_t size = request->static_response != NULL ?
                                    request->static_response_size :
                                    m_bstring_size(request->response);
            const void* body = request->static_response != NULL ?
                                   request->static_response :
                                   m_bstring_view(request->response, 0, size);
            rpc_send(
                client,
                &parsed,
                request->status,
                rpc_status_text(request->status),
                m_string_get_cstr(headers),
                body,
                size);
            m_string_clear(headers);
        } else {
            // The main thread may still run it, but must not call the handler anymore
            atomic_store(&job->cancelled, true);
        }
        rpc_job_unref(job);
    }

    m_string_clear(parsed.method);
    m_string_clear(parsed.path);
    m_string_clear(parsed.origin);
    m_bstring_clear(parsed.body);
}

static plat_thread_result_t rpc_thread(void* ctx) {
    rpc_t* rpc = ctx;
    while(!atomic_load(&rpc->quit)) {
        plat_socket_t* client = plat_socket_accept(rpc->listener, RPC_POLL_MS);
        if(client == NULL) continue;
        // Woken up to quit
        if(atomic_load(&rpc->quit)) {
            plat_socket_close(client);
            break;
        }
        // One at a time like Python's TCPServer, requests are small and handled quickly
        rpc_serve(rpc, client);
        plat_socket_close(client);
    }
    return 0;
}

rpc_t* rpc_init(uint16_t port, rpc_handler_t handler, void* ctx, m_string_ptr error) {
    char reason[256] = {0};
    plat_socket_t* listener = plat_socket_listen_local(port, reason, sizeof(reason));
    if(listener == NULL) {
        PLAT_LOG_W(PFX, "Can't listen on port %u: %s", port, reason);
        if(error != NULL) m_string_set_cstr(error, reason);
        return NULL;
    }
    rpc_t* rpc = malloc(sizeof(rpc_t));
    rpc->listener = listener;
    atomic_init(&rpc->quit, false);
    rpc->handler = handler;
    rpc->ctx = ctx;
    rpc->thread = plat_thread_start("rpc", rpc_thread, rpc, RPC_THREAD_STACK);
    PLAT_LOG_I(PFX, "Server started on 127.0.0.1:%u", rpc_port(rpc));
    return rpc;
}

uint16_t rpc_port(rpc_t* rpc) {
    return plat_socket_port(rpc->listener);
}

void rpc_free(rpc_t* rpc) {
    atomic_store(&rpc->quit, true);
    // Without waiting for the poll to time out
    plat_socket_t* wakeup = plat_socket_connect_local(rpc_port(rpc));
    plat_thread_join(rpc->thread, NULL, PLAT_TIMEOUT_FOREVER);
    if(wakeup != NULL) plat_socket_close(wakeup);
    plat_socket_close(rpc->listener);
    free(rpc);
    PLAT_LOG_D(PFX, "Server stopped");
}

bool rpc_post_local(uint16_t port, const char* path) {
    plat_socket_t* socket = plat_socket_connect_local(port);
    if(socket == NULL) return false;
    m_string_t request;
    m_string_init_printf(
        request,
        "POST %s HTTP/1.0\r\nHost: 127.0.0.1:%u\r\nContent-Length: 0\r\n\r\n",
        path,
        port);
    bool ok = plat_socket_send(socket, m_string_get_cstr(request), m_string_size(request), 5000);
    m_string_clear(request);
    char status[16] = {0};
    size_t received = 0;
    while(ok && received < sizeof(status) - 1) {
        const int64_t count = plat_socket_recv(
            socket,
            status + received,
            sizeof(status) - 1 - received,
            5000);
        if(count <= 0) break;
        received += (size_t)count;
    }
    plat_socket_close(socket);
    return ok && strncmp(status, "HTTP/1.0 200 ", 13) == 0;
}
