#pragma once

#include <plat/plat.h>

#include "types/cookie.h"
#include "types/msgbox.h"

// HTTP client, all transfers run on a single network thread.
// Only the main thread can call these functions, unless noted otherwise.
typedef struct net_t net_t;

// Valid from net_submit() until its done function returns
typedef struct net_request_t net_request_t;

// Shared by requests that should be limited together, valid until net_free()
typedef struct net_limit_t net_limit_t;

typedef enum : uint8_t {
    NET_PROXY_NONE,
    // Resolves hostnames locally, like Python
    NET_PROXY_SOCKS4,
    // Resolves hostnames through the proxy, like Python
    NET_PROXY_SOCKS5,
    NET_PROXY_HTTP,
} net_proxy_t;

// Defaults for all requests, copied
typedef struct {
    net_proxy_t proxy;
    const char* proxy_host;
    int32_t proxy_port;
    // Can be NULL or empty
    const char* proxy_username;
    const char* proxy_password;
    // In seconds
    int32_t timeout;
    int32_t attempts;
    bool insecure_ssl;
} net_config_t;

typedef enum : uint8_t {
    NET_METHOD_GET,
    NET_METHOD_POST,
} net_method_t;

typedef struct {
    const char* name;
    const char* value;
} net_header_t;

typedef enum : uint8_t {
    // Got a full response, can still have an error status
    NET_ERROR_NONE,
    NET_ERROR_CANCELLED,
    // Host doesn't exist, or there is no connection
    NET_ERROR_RESOLVE,
    NET_ERROR_CONNECT,
    NET_ERROR_TIMEOUT,
    NET_ERROR_TLS,
    // Couldn't write to the requested file
    NET_ERROR_FILE,
    NET_ERROR_OTHER,
} net_error_t;

typedef struct {
    net_error_t error;
    // Technical description of the error, for the user
    m_string_t error_message;
    int32_t status;
    // After redirects
    m_string_t url;
    // As "Name: value", use net_response_header()
    m_string_list_t headers;
    // Empty when using a file or data function
    m_bstring_t body;
} net_response_t;

// Runs on the main thread from plat_run_tick(), exactly once for each request, and must free ctx.
// The response is freed after this returns, but its body can be moved out.
// When cancelled it must not submit more work, objects it is for might be gone by now.
typedef void (*net_done_t)(void* ctx, net_response_t* response);

// Runs on the main thread, total is 0 if unknown
typedef void (*net_progress_t)(void* ctx, int64_t received, int64_t total);

// Runs on the network thread, so it must be quick and only touch what ctx owns
typedef void (*net_data_t)(net_request_t* request, void* ctx, const void* data, size_t size);

#define NET_REQUEST_LIMITS (2)

// Everything is copied, 0 or NULL where not needed
typedef struct {
    net_method_t method;
    const char* url;
    const net_header_t* headers;
    size_t headers_count;
    // Only sent to the host in the url, not to others it redirects to
    const cookie_dict_t* cookies;
    // Sent as a form unless there is a Content-Type header
    const void* body;
    size_t body_size;
    // For the whole request, in seconds. 0 for the default.
    int32_t timeout;
    // Retries only when there is no response, not for error status. 0 for the default.
    int32_t attempts;
    bool no_redirects;
    bool insecure_ssl;
    // Each one must allow it to start
    net_limit_t* limits[NET_REQUEST_LIMITS];
    // Started before waiting requests without it, for follow ups that shouldn't wait behind the
    // others sharing a limit
    bool first;
    // Save body to a file instead of memory, removed if the request fails
    plat_path_t* file;
    // Pass body to this instead of keeping it in memory. Not retried after the first call.
    net_data_t data;
    net_progress_t progress;
    net_done_t done;
    void* ctx;
} net_request_params_t;

net_t* net_init();
// Cancels all requests and waits for them to be done
void net_free(net_t* net);

// Only affects requests submitted after this
void net_configure(net_t* net, const net_config_t* config);

// At most max_active requests at once, starting at least interval_ms apart. 0 for no limit.
net_limit_t* net_limit_add(net_t* net, int32_t max_active, int32_t interval_ms);
void net_limit_set(net_limit_t* limit, int32_t max_active, int32_t interval_ms);

net_request_t* net_submit(net_t* net, const net_request_params_t* params);
size_t net_pending(const net_t* net);

// Can also be called from the data function
void net_cancel(net_request_t* request);
// Of the response being received, only from the data function
int32_t net_request_status(net_request_t* request);

// NULL if missing, name is not case sensitive. The last one if there are multiple.
const char* net_response_header(const net_response_t* response, const char* name);

// Message for the user about a failed request, only for actual errors
msgbox_t* net_response_msgbox(const net_response_t* response);
