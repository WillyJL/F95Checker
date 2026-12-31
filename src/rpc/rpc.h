#pragma once

#include <plat/plat.h>

// Minimal HTTP server for the browser extensions on 127.0.0.1, like Python's rpc_thread. Requests
// are read on the server thread and handled on the main thread. Only the main thread can call
// these functions.
typedef struct rpc_t rpc_t;

typedef enum : uint8_t {
    RPC_METHOD_GET,
    RPC_METHOD_POST,
} rpc_method_t;

typedef struct {
    rpc_method_t method;
    const char* path;
    // Never NULL
    const char* body;
    size_t body_size;

    // Filled by the handler, 200 with an empty octet-stream body if left as is
    int32_t status;
    const char* content_type;
    const char* cache_control;
    m_bstring_t response;
    // Sent instead of response when set, must stay valid
    const void* static_response;
    size_t static_response_size;
} rpc_request_t;

// Called on the main thread
typedef void (*rpc_handler_t)(void* ctx, rpc_request_t* request);

// Port 0 picks a free one. Returns NULL and writes the reason to error if it can't listen.
rpc_t* rpc_init(uint16_t port, rpc_handler_t handler, void* ctx, m_string_ptr error);

uint16_t rpc_port(rpc_t* rpc);

// Requests still waiting for the main thread are dropped, the handler is not called after this
void rpc_free(rpc_t* rpc);

// Like Python, requests without an origin come from local apps and are allowed
bool rpc_origin_allowed(const char* origin);

// Posts to a server on 127.0.0.1 without a body, true if it answered with 200. Any thread.
bool rpc_post_local(uint16_t port, const char* path);
