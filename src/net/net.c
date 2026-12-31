#include "_net.h"

#include <plat/_plat_app.h>
#include <stdatomic.h>

#define NET_THREAD_STACK (1024 * 1024)

// Same as aiohttp
#define NET_MAX_ACTIVE (100)

// Nothing to wait for, new requests wake it up
#define NET_IDLE_MS (60 * 60 * 1000)

struct net_limit_t {
    atomic_int max_active;
    atomic_int interval_ms;

    // Only used on the network thread
    int32_t active;
    plat_time_ms_t next_start;
};

struct net_request_t {
    net_t* net;

    // Set when submitted, only read after that
    net_method_t method;
    m_string_t url;
    struct curl_slist* headers;
    m_string_t cookies;
    m_bstring_t body;
    int32_t timeout;
    bool no_redirects;
    bool insecure_ssl;
    net_proxy_t proxy;
    m_string_t proxy_host;
    int32_t proxy_port;
    m_string_t proxy_username;
    m_string_t proxy_password;
    net_limit_t* limits[NET_REQUEST_LIMITS];
    bool first;
    plat_path_t* file_path;
    net_data_t data;
    net_progress_t progress;
    net_done_t done;
    void* ctx;

    atomic_bool cancelled;
    atomic_llong received;
    atomic_llong total;
    // There is already one that will pick up the latest values
    atomic_bool progress_queued;

    // Used on the network thread, then handed over to the main thread for done
    int32_t attempts;
    CURL* easy;
    FILE* file;
    bool file_created;
    bool file_failed;
    char error_buffer[CURL_ERROR_SIZE];
    net_response_t response;
};

M_LIST_DUALF_DEF(net_request_ptr_list, net_request_t*, M_PTR_OPLIST)
#define M_OPL_net_request_ptr_list_t() M_LIST_DUALF_OPLIST(net_request_ptr_list, M_PTR_OPLIST)

M_ARRAY_DEF(net_limit_ptr_array, net_limit_t*, M_PTR_OPLIST)
#define M_OPL_net_limit_ptr_array_t() M_ARRAY_OPLIST(net_limit_ptr_array, M_PTR_OPLIST)

struct net_t {
    plat_thread_t* thread;
    CURLM* multi;
    const char* ca_path;
    m_string_t user_agent;
    atomic_bool quit;

    // Protects submitted
    plat_mutex_t* mutex;
    net_request_ptr_list_t submitted;

    // Only used on the network thread
    net_request_ptr_list_t waiting;
    // Started before waiting
    net_request_ptr_list_t waiting_first;
    net_request_ptr_list_t active;

    // Only used on the main thread
    net_limit_ptr_array_t limits;
    size_t pending;
    net_proxy_t proxy;
    m_string_t proxy_host;
    int32_t proxy_port;
    m_string_t proxy_username;
    m_string_t proxy_password;
    int32_t timeout;
    int32_t attempts;
    bool insecure_ssl;
};

static bool net_request_is_cancelled(const net_request_t* request) {
    return atomic_load(&request->cancelled) || atomic_load(&request->net->quit);
}

static void net_request_free(net_request_t* request) {
    m_string_clear(request->url);
    curl_slist_free_all(request->headers);
    m_string_clear(request->cookies);
    m_bstring_clear(request->body);
    m_string_clear(request->proxy_host);
    m_string_clear(request->proxy_username);
    m_string_clear(request->proxy_password);
    if(request->file_path != NULL) {
        plat_path_free(request->file_path);
    }
    m_string_clear(request->response.error_message);
    m_string_clear(request->response.url);
    m_string_list_clear(request->response.headers);
    m_bstring_clear(request->response.body);
    free(request);
}

// Delivery on the main thread

static void net_deliver_progress(void* ctx) {
    net_request_t* request = ctx;
    atomic_store(&request->progress_queued, false);
    if(net_request_is_cancelled(request)) return;
    request->progress(request->ctx, atomic_load(&request->received), atomic_load(&request->total));
}

static void net_deliver_done(void* ctx) {
    net_request_t* request = ctx;
    net_response_t* response = &request->response;
    // Could have been cancelled after it finished
    if(net_request_is_cancelled(request)) {
        response->error = NET_ERROR_CANCELLED;
        m_string_set(response->error_message, "Cancelled");
    }
    // Could be something else if it wasn't created by this request
    if(response->error != NET_ERROR_NONE && request->file_created) {
        remove(plat_path_cstr(request->file_path));
    }
    request->done(request->ctx, response);
    request->net->pending--;
    net_request_free(request);
}

// Transfer callbacks

static size_t net_on_header(char* data, size_t size, size_t count, void* ctx) {
    UNUSED(size);
    net_request_t* request = ctx;

    size_t len = count;
    while(len > 0 && (data[len - 1] == '\r' || data[len - 1] == '\n')) {
        len--;
    }
    if(len >= 5 && strncmp(data, "HTTP/", 5) == 0) {
        // Another response, after a redirect or informational one
        m_string_list_reset(request->response.headers);
    } else if(len > 0) {
        m_string_t* header = m_string_list_push_back_new(request->response.headers);
        m_string_set_cstrn(*header, data, len);
    }
    return count;
}

static size_t net_on_data(char* data, size_t size, size_t count, void* ctx) {
    UNUSED(size);
    net_request_t* request = ctx;
    if(net_request_is_cancelled(request)) {
        return CURL_WRITEFUNC_ERROR;
    }

    if(request->data != NULL) {
        // Can't take back what was already passed on
        request->attempts = 0;
        request->data(request, request->ctx, data, count);
    } else if(request->file != NULL) {
        if(fwrite(data, 1, count, request->file) != count) {
            request->file_failed = true;
            return CURL_WRITEFUNC_ERROR;
        }
    } else {
        m_bstring_push_back_bytes(request->response.body, count, data);
    }

    atomic_fetch_add(&request->received, (long long)count);
    if(request->progress != NULL && !atomic_exchange(&request->progress_queued, true)) {
        curl_off_t total = 0;
        curl_easy_getinfo(request->easy, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &total);
        atomic_store(&request->total, MAX(total, (curl_off_t)0));
        plat_run_soon(net_deliver_progress, request);
    }
    return count;
}

// Network thread

static net_error_t net_error_from_curl(CURLcode code) {
    switch(code) {
    case CURLE_OK:
        return NET_ERROR_NONE;
    case CURLE_COULDNT_RESOLVE_HOST:
        return NET_ERROR_RESOLVE;
    case CURLE_COULDNT_RESOLVE_PROXY:
    case CURLE_COULDNT_CONNECT:
    case CURLE_PROXY:
        return NET_ERROR_CONNECT;
    case CURLE_OPERATION_TIMEDOUT:
        return NET_ERROR_TIMEOUT;
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_PEER_FAILED_VERIFICATION:
    case CURLE_SSL_CACERT_BADFILE:
    case CURLE_SSL_CERTPROBLEM:
    case CURLE_SSL_CIPHER:
    case CURLE_SSL_ISSUER_ERROR:
        return NET_ERROR_TLS;
    default:
        return NET_ERROR_OTHER;
    }
}

static void net_request_fail(net_request_t* request, net_error_t error, const char* message) {
    request->response.error = error;
    m_string_set(request->response.error_message, message);
}

static void net_request_setup_proxy(net_request_t* request) {
    CURL* easy = request->easy;
    // Otherwise curl checks environment variables, and could bypass the proxy because of them
    curl_easy_setopt(easy, CURLOPT_NOPROXY, "");
    if(request->proxy == NET_PROXY_NONE) {
        curl_easy_setopt(easy, CURLOPT_PROXY, "");
        return;
    }

    long type = CURLPROXY_HTTP;
    switch(request->proxy) {
    case NET_PROXY_SOCKS4:
        type = CURLPROXY_SOCKS4;
        break;
    case NET_PROXY_SOCKS5:
        type = CURLPROXY_SOCKS5_HOSTNAME;
        break;
    case NET_PROXY_HTTP:
    case NET_PROXY_NONE:
        break;
    }
    curl_easy_setopt(easy, CURLOPT_PROXYTYPE, type);
    curl_easy_setopt(easy, CURLOPT_PROXY, m_string_get_cstr(request->proxy_host));
    curl_easy_setopt(easy, CURLOPT_PROXYPORT, (long)request->proxy_port);
    // Python always uses CONNECT, even without TLS
    curl_easy_setopt(easy, CURLOPT_HTTPPROXYTUNNEL, 1L);
    curl_easy_setopt(easy, CURLOPT_SUPPRESS_CONNECT_HEADERS, 1L);
    if(!m_string_empty_p(request->proxy_username)) {
        curl_easy_setopt(easy, CURLOPT_PROXYUSERNAME, m_string_get_cstr(request->proxy_username));
        curl_easy_setopt(easy, CURLOPT_PROXYPASSWORD, m_string_get_cstr(request->proxy_password));
    }
}

// Returns false and sets the error if it can't be started
static bool net_request_start(net_t* net, net_request_t* request) {
    if(request->proxy != NET_PROXY_NONE && m_string_empty_p(request->proxy_host)) {
        // For curl this means no proxy
        net_request_fail(request, NET_ERROR_CONNECT, "Proxy host is not set");
        return false;
    }
    if(request->file_path != NULL) {
        request->file = plat_path_open(request->file_path, "wb");
        if(request->file == NULL) {
            net_request_fail(request, NET_ERROR_FILE, "Could not open the file for writing");
            return false;
        }
        request->file_created = true;
    }

    CURL* easy = curl_easy_init();
    plat_assert(easy != NULL);
    request->easy = easy;
    request->error_buffer[0] = '\0';
    curl_easy_setopt(easy, CURLOPT_PRIVATE, request);
    curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, request->error_buffer);
    curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(easy, CURLOPT_PROTOCOLS_STR, "http,https");

    curl_easy_setopt(easy, CURLOPT_URL, m_string_get_cstr(request->url));
    if(request->method == NET_METHOD_POST) {
        curl_easy_setopt(easy, CURLOPT_POST, 1L);
        curl_easy_setopt(
            easy,
            CURLOPT_POSTFIELDSIZE_LARGE,
            (curl_off_t)m_bstring_size(request->body));
        curl_easy_setopt(easy, CURLOPT_POSTFIELDS, m_bstring_get_cstr(request->body));
    }
    curl_easy_setopt(easy, CURLOPT_USERAGENT, m_string_get_cstr(net->user_agent));
    curl_easy_setopt(easy, CURLOPT_HTTPHEADER, request->headers);
    if(!m_string_empty_p(request->cookies)) {
        curl_easy_setopt(easy, CURLOPT_COOKIE, m_string_get_cstr(request->cookies));
    }
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, request->no_redirects ? 0L : 1L);
    curl_easy_setopt(easy, CURLOPT_TIMEOUT_MS, (long)request->timeout * 1000L);
    // Default is 5 minutes, let the timeout above decide
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT_MS, (long)request->timeout * 1000L);

    if(request->insecure_ssl) {
        curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    curl_easy_setopt(easy, CURLOPT_CAPATH, NULL);
    if(net->ca_path != NULL) {
        curl_easy_setopt(easy, CURLOPT_CAINFO, net->ca_path);
    } else {
        struct curl_blob blob = {
            .data = (void*)net_ca_bundle,
            .len = net_ca_bundle_size,
            .flags = CURL_BLOB_NOCOPY,
        };
        curl_easy_setopt(easy, CURLOPT_CAINFO_BLOB, &blob);
#if PLAT_OS == PLAT_OS_WINDOWS
        curl_easy_setopt(easy, CURLOPT_SSL_OPTIONS, (long)CURLSSLOPT_NATIVE_CA);
#endif
    }
    net_request_setup_proxy(request);

    curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, net_on_header);
    curl_easy_setopt(easy, CURLOPT_HEADERDATA, request);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, net_on_data);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, request);

    PLAT_LOG_T(PFX, "Requesting '%s'", m_string_get_cstr(request->url));
    plat_assert(curl_multi_add_handle(net->multi, easy) == CURLM_OK);
    return true;
}

static void net_request_close(net_t* net, net_request_t* request) {
    if(request->easy != NULL) {
        curl_multi_remove_handle(net->multi, request->easy);
        curl_easy_cleanup(request->easy);
        request->easy = NULL;
    }
    if(request->file != NULL) {
        // Can fail to write what is still buffered
        if(fclose(request->file) != 0) {
            request->file_failed = true;
        }
        request->file = NULL;
    }
}

// Main thread can free the request at any point after this
static void net_request_finish(net_request_t* request) {
    const net_response_t* response = &request->response;
    PLAT_LOG_T(
        PFX,
        "Finished '%s' with status %d%s%s",
        m_string_get_cstr(request->url),
        response->status,
        response->error != NET_ERROR_NONE ? ": " : "",
        m_string_get_cstr(response->error_message));
    plat_run_soon(net_deliver_done, request);
}

// Returns true if it should be started again
static bool net_request_complete(net_t* net, net_request_t* request, CURLcode code) {
    net_response_t* response = &request->response;
    response->error = net_error_from_curl(code);
    if(code != CURLE_OK) {
        m_string_set(
            response->error_message,
            request->error_buffer[0] != '\0' ? request->error_buffer : curl_easy_strerror(code));
        m_string_strim(response->error_message);
    }
    long status = 0;
    curl_easy_getinfo(request->easy, CURLINFO_RESPONSE_CODE, &status);
    response->status = (int32_t)status;
    const char* url = NULL;
    curl_easy_getinfo(request->easy, CURLINFO_EFFECTIVE_URL, &url);
    if(url != NULL) {
        m_string_set(response->url, url);
    }

    net_request_close(net, request);
    if(request->file_failed) {
        // Curl doesn't know the reason, and retrying won't help
        net_request_fail(request, NET_ERROR_FILE, "Could not write to the file");
        return false;
    }
    if(response->error == NET_ERROR_NONE || --request->attempts <= 0 ||
       net_request_is_cancelled(request)) {
        return false;
    }

    PLAT_LOG_D(
        PFX,
        "Retrying '%s': %s",
        m_string_get_cstr(request->url),
        m_string_get_cstr(response->error_message));
    response->error = NET_ERROR_NONE;
    m_string_reset(response->error_message);
    response->status = 0;
    m_string_list_reset(response->headers);
    m_bstring_reset(response->body);
    atomic_store(&request->received, 0);
    return true;
}

static void net_limit_release(net_request_t* request) {
    for(size_t i = 0; i < NET_REQUEST_LIMITS; i++) {
        if(request->limits[i] != NULL) {
            request->limits[i]->active--;
        }
    }
}

static void net_request_wait(net_t* net, net_request_t* request) {
    net_request_ptr_list_push_back(request->first ? net->waiting_first : net->waiting, request);
}

static void net_cancel_waiting(net_request_ptr_list_t waiting) {
    for each(net_request_t**, request, net_request_ptr_list_t, waiting) {
        if(!net_request_is_cancelled(*request)) continue;
        net_request_finish(*request);
        net_request_ptr_list_remove(waiting, request_it);
    }
}

static void net_cancel_requests(net_t* net) {
    net_cancel_waiting(net->waiting_first);
    net_cancel_waiting(net->waiting);
    for each(net_request_t**, request, net_request_ptr_list_t, net->active) {
        if(!net_request_is_cancelled(*request)) continue;
        net_limit_release(*request);
        net_request_close(net, *request);
        net_request_finish(*request);
        net_request_ptr_list_remove(net->active, request_it);
    }
}

// How long until the limits allow it to start, 0 if they do now
static int32_t net_limits_wait(net_request_t* request, plat_time_ms_t now) {
    int32_t wait = 0;
    for(size_t i = 0; i < NET_REQUEST_LIMITS; i++) {
        const net_limit_t* limit = request->limits[i];
        if(limit == NULL) continue;
        const int32_t max_active = atomic_load(&limit->max_active);
        if(max_active > 0 && limit->active >= max_active) return NET_IDLE_MS;
        if(now < limit->next_start) {
            wait = MAX(wait, (int32_t)(limit->next_start - now));
        }
    }
    return wait;
}

// Returns how long until another request can start
static int32_t net_start_waiting(net_t* net, net_request_ptr_list_t waiting, int32_t wait) {
    size_t active = net_request_ptr_list_size(net->active);
    for each(net_request_t**, request, net_request_ptr_list_t, waiting) {
        if(active >= NET_MAX_ACTIVE) break;

        const plat_time_ms_t now = plat_time_get_mono_ms();
        const int32_t limits_wait = net_limits_wait(*request, now);
        if(limits_wait > 0) {
            wait = MIN(wait, limits_wait);
            continue;
        }
        for(size_t i = 0; i < NET_REQUEST_LIMITS; i++) {
            net_limit_t* limit = (*request)->limits[i];
            if(limit != NULL) {
                limit->next_start = now + atomic_load(&limit->interval_ms);
            }
        }

        if(net_request_start(net, *request)) {
            net_request_ptr_list_push_back(net->active, *request);
            for(size_t i = 0; i < NET_REQUEST_LIMITS; i++) {
                if((*request)->limits[i] != NULL) (*request)->limits[i]->active++;
            }
            active++;
        } else {
            net_request_finish(*request);
        }
        net_request_ptr_list_remove(waiting, request_it);
    }
    return wait;
}

static int32_t net_start_requests(net_t* net) {
    const int32_t wait = net_start_waiting(net, net->waiting_first, NET_IDLE_MS);
    return net_start_waiting(net, net->waiting, wait);
}

// Returns true if any finished, which can allow others to start
static bool net_finish_requests(net_t* net) {
    bool finished = false;
    CURLMsg* msg;
    int remaining;
    while((msg = curl_multi_info_read(net->multi, &remaining)) != NULL) {
        if(msg->msg != CURLMSG_DONE) continue;
        finished = true;
        net_request_t* request = NULL;
        curl_easy_getinfo(msg->easy_handle, CURLINFO_PRIVATE, &request);
        for each(net_request_t**, active, net_request_ptr_list_t, net->active) {
            if(*active != request) continue;
            net_request_ptr_list_remove(net->active, active_it);
            break;
        }
        net_limit_release(request);
        // Frees msg
        if(net_request_complete(net, request, msg->data.result)) {
            net_request_wait(net, request);
        } else {
            net_request_finish(request);
        }
    }
    return finished;
}

static plat_thread_result_t net_thread(void* ctx) {
    net_t* net = ctx;
    PLAT_LOG_T(PFX, "Thread started");

    while(true) {
        // Checked first, to not miss anything submitted before quitting
        const bool quit = atomic_load(&net->quit);
        if(quit) {
            // Don't wait for DNS requests that are still running
            curl_multi_setopt(net->multi, CURLMOPT_QUICK_EXIT, 1L);
        }

        plat_mutex_acquire(net->mutex, PLAT_TIMEOUT_FOREVER);
        while(!net_request_ptr_list_empty_p(net->submitted)) {
            net_request_t* request;
            net_request_ptr_list_pop_front(&request, net->submitted);
            net_request_wait(net, request);
        }
        plat_mutex_release(net->mutex);

        net_cancel_requests(net);
        if(quit) break;

        const int32_t wait = net_start_requests(net);
        int running;
        plat_assert(curl_multi_perform(net->multi, &running) == CURLM_OK);
        if(net_finish_requests(net)) continue;
        plat_assert(curl_multi_poll(net->multi, NULL, 0, wait, NULL) == CURLM_OK);
    }

    PLAT_LOG_T(PFX, "Thread stopped");
    return 0;
}

// Public functions

net_t* net_init() {
    // Never cleaned up, DNS threads that were not waited for when quitting can still be running
    static bool curl_initialized = false;
    if(!curl_initialized) {
        plat_assert(curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK);
        curl_initialized = true;
    }

    net_t* net = malloc(sizeof(net_t));
    net->multi = curl_multi_init();
    plat_assert(net->multi != NULL);
    net->ca_path = net_ca_system_path();
    PLAT_LOG_D(PFX, "Using CA certificates from %s", net->ca_path ? net->ca_path : "bundle");
    m_string_init_printf(
        net->user_agent,
        PLAT_APP_NAME "/" PLAT_APP_VERSION " libcurl/%s",
        curl_version_info(CURLVERSION_NOW)->version);
    atomic_init(&net->quit, false);

    net->mutex = plat_mutex_alloc(PLAT_MUTEX_TYPE_NORMAL);
    net_request_ptr_list_init(net->submitted);
    net_request_ptr_list_init(net->waiting);
    net_request_ptr_list_init(net->waiting_first);
    net_request_ptr_list_init(net->active);

    net_limit_ptr_array_init(net->limits);
    net->pending = 0;
    m_string_init(net->proxy_host);
    m_string_init(net->proxy_username);
    m_string_init(net->proxy_password);
    net_configure(net, &(net_config_t){.timeout = 30, .attempts = 1});

    net->thread = plat_thread_start("net", net_thread, net, NET_THREAD_STACK);
    return net;
}

void net_free(net_t* net) {
    PLAT_LOG_D(PFX, "Stopping thread, %zu requests pending...", net->pending);
    atomic_store(&net->quit, true);
    curl_multi_wakeup(net->multi);
    plat_thread_join(net->thread, NULL, PLAT_TIMEOUT_FOREVER);

    // Every request was handed back by now, let them free what they own
    while(net->pending > 0) {
        plat_run_tick();
    }

    curl_multi_cleanup(net->multi);
    net_request_ptr_list_clear(net->submitted);
    net_request_ptr_list_clear(net->waiting);
    net_request_ptr_list_clear(net->waiting_first);
    net_request_ptr_list_clear(net->active);
    plat_mutex_free(net->mutex);
    for each(net_limit_t**, limit, net_limit_ptr_array_t, net->limits) {
        free(*limit);
    }
    net_limit_ptr_array_clear(net->limits);
    m_string_clear(net->user_agent);
    m_string_clear(net->proxy_host);
    m_string_clear(net->proxy_username);
    m_string_clear(net->proxy_password);
    free(net);
}

void net_configure(net_t* net, const net_config_t* config) {
    net->proxy = config->proxy;
    m_string_set(net->proxy_host, config->proxy_host ? config->proxy_host : "");
    if(strchr(m_string_get_cstr(net->proxy_host), ':') != NULL &&
       m_string_get_char(net->proxy_host, 0) != '[') {
        // IPv6, otherwise the last part looks like a port
        m_string_printf(net->proxy_host, "[%s]", config->proxy_host);
    }
    net->proxy_port = config->proxy_port;
    m_string_set(net->proxy_username, config->proxy_username ? config->proxy_username : "");
    m_string_set(net->proxy_password, config->proxy_password ? config->proxy_password : "");
    net->timeout = MAX(config->timeout, 1);
    net->attempts = MAX(config->attempts, 1);
    net->insecure_ssl = config->insecure_ssl;
}

net_limit_t* net_limit_add(net_t* net, int32_t max_active, int32_t interval_ms) {
    net_limit_t* limit = malloc(sizeof(net_limit_t));
    atomic_init(&limit->max_active, max_active);
    atomic_init(&limit->interval_ms, interval_ms);
    limit->active = 0;
    limit->next_start = 0;
    net_limit_ptr_array_push_back(net->limits, limit);
    return limit;
}

void net_limit_set(net_limit_t* limit, int32_t max_active, int32_t interval_ms) {
    atomic_store(&limit->max_active, max_active);
    atomic_store(&limit->interval_ms, interval_ms);
}

static void net_request_add_header(net_request_t* request, const char* name, const char* value) {
    // Values can come from outside, don't let them add more headers
    if(strpbrk(name, "\r\n") != NULL || strpbrk(value, "\r\n") != NULL) {
        PLAT_LOG_W(PFX, "Skipping invalid header '%s'", name);
        return;
    }
    m_string_t header;
    // Curl needs a semicolon for empty headers, with a colon it removes them
    m_string_init_printf(header, value[0] != '\0' ? "%s: %s" : "%s;", name, value);
    request->headers = curl_slist_append(request->headers, m_string_get_cstr(header));
    m_string_clear(header);
}

static void net_request_add_cookie(net_request_t* request, const char* name, const char* value) {
    if(strpbrk(name, "\r\n;=") != NULL || strpbrk(value, "\r\n;") != NULL) {
        PLAT_LOG_W(PFX, "Skipping invalid cookie '%s'", name);
        return;
    }
    if(!m_string_empty_p(request->cookies)) {
        m_string_cat(request->cookies, "; ");
    }
    m_string_cat_printf(request->cookies, "%s=%s", name, value);
}

void net_url_escape(m_string_ptr escaped, const char* url) {
    m_string_reset(escaped);
    for(const char* c = url; *c != '\0'; c++) {
        if(*c <= ' ' || *c >= 0x7F || strchr("\"<>\\^`{|}", *c) != NULL) {
            m_string_cat_printf(escaped, "%%%02X", (uint8_t)*c);
        } else {
            m_string_push_back(escaped, *c);
        }
    }
}

net_request_t* net_submit(net_t* net, const net_request_params_t* params) {
    plat_assert(params->url);
    plat_assert(params->done);
    plat_assert(params->file == NULL || params->data == NULL);
    plat_assert(params->method == NET_METHOD_POST || params->body_size == 0);

    net_request_t* request = calloc(1, sizeof(net_request_t));
    request->net = net;
    request->method = params->method;
    m_string_init(request->url);
    net_url_escape(request->url, params->url);
    for(size_t i = 0; i < params->headers_count; i++) {
        net_request_add_header(request, params->headers[i].name, params->headers[i].value);
    }
    m_string_init(request->cookies);
    if(params->cookies != NULL) {
        for each(const cookie_dict_itref_t*, cookie, cookie_dict_t, *params->cookies) {
            net_request_add_cookie(
                request,
                m_string_get_cstr(cookie->key),
                m_string_get_cstr(cookie->value));
        }
    }
    m_bstring_init(request->body);
    if(params->body_size > 0) {
        m_bstring_push_back_bytes(request->body, params->body_size, params->body);
    }
    request->timeout = params->timeout > 0 ? params->timeout : net->timeout;
    request->attempts = params->attempts > 0 ? params->attempts : net->attempts;
    request->no_redirects = params->no_redirects;
    request->insecure_ssl = params->insecure_ssl || net->insecure_ssl;
    request->proxy = net->proxy;
    m_string_init_set(request->proxy_host, net->proxy_host);
    request->proxy_port = net->proxy_port;
    m_string_init_set(request->proxy_username, net->proxy_username);
    m_string_init_set(request->proxy_password, net->proxy_password);
    for(size_t i = 0; i < NET_REQUEST_LIMITS; i++) {
        request->limits[i] = params->limits[i];
    }
    request->first = params->first;
    request->file_path = params->file != NULL ? plat_path_dup(params->file) : NULL;
    request->data = params->data;
    request->progress = params->progress;
    request->done = params->done;
    request->ctx = params->ctx;

    atomic_init(&request->cancelled, false);
    atomic_init(&request->received, 0);
    atomic_init(&request->total, 0);
    atomic_init(&request->progress_queued, false);

    request->response.error = NET_ERROR_NONE;
    m_string_init(request->response.error_message);
    m_string_init(request->response.url);
    m_string_list_init(request->response.headers);
    m_bstring_init(request->response.body);

    net->pending++;
    if(atomic_load(&net->quit)) {
        // Another callback can still submit while quitting, but the thread is gone
        plat_run_soon(net_deliver_done, request);
        return request;
    }

    plat_mutex_acquire(net->mutex, PLAT_TIMEOUT_FOREVER);
    net_request_ptr_list_push_back(net->submitted, request);
    plat_mutex_release(net->mutex);
    curl_multi_wakeup(net->multi);
    return request;
}

size_t net_pending(const net_t* net) {
    return net->pending;
}

void net_cancel(net_request_t* request) {
    atomic_store(&request->cancelled, true);
    curl_multi_wakeup(request->net->multi);
}

int32_t net_request_status(net_request_t* request) {
    long status = 0;
    curl_easy_getinfo(request->easy, CURLINFO_RESPONSE_CODE, &status);
    return (int32_t)status;
}

const char* net_response_header(const net_response_t* response, const char* name) {
    const size_t name_len = strlen(name);
    const char* value = NULL;
    for each(const m_string_t*, header, m_string_list_t, response->headers) {
        const char* text = m_string_get_cstr(*header);
        if(strncasecmp(text, name, name_len) != 0 || text[name_len] != ':') continue;
        value = &text[name_len + 1];
        value += strspn(value, " \t");
    }
    return value;
}

msgbox_t* net_response_msgbox(const net_response_t* response) {
    plat_assert(response->error != NET_ERROR_NONE);

    if(response->error == NET_ERROR_FILE) {
        msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_ERROR, "Download error", "");
        m_string_printf(
            msgbox->message,
            "Failed saving a downloaded file:\n%s",
            m_string_get_cstr(response->error_message));
        return msgbox;
    }

    msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_WARN, "Connection error", "");
    m_string_printf(
        msgbox->message,
        "A connection request has failed:\n"
        "%s\n"
        "\n"
        "Possible causes include:\n"
        " - You're not connected to the internet, or your connection is unstable\n"
        " - Your timeout value is too low, try increasing it in settings\n"
        " - The server is experiencing difficulties, try waiting a bit and retrying\n"
        " - The web address is blocked in your country, network, antivirus, DNS or firewall, try a "
        "VPN\n"
        " - You are refreshing with too many connections, try lowering them in settings\n"
        " - Your retries value is too low, try increasing it in settings (last resort!)",
        m_string_get_cstr(response->error_message));
    m_string_printf(msgbox->more, "Requested url: %s", m_string_get_cstr(response->url));
    return msgbox;
}
