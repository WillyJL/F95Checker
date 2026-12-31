#include "webview.h"

#include <json-c/json.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define PFX "Webview"

#define WEBVIEW_THREAD_STACK (128 * 1024)
// Its output ends when it exits, unless it was detached and is still running
#define WEBVIEW_EXIT_WAIT_MS 500

struct webview_t {
    plat_proc_t* proc;
    plat_thread_t* thread;
    webview_callback_t callback;
    void* ctx;
    // Only touched on the main thread, where all deliveries run
    bool freed;
    bool detached;
};

typedef struct {
    webview_t* webview;
    webview_event_type_t type;
    m_string_t name;
    m_string_t value;
    bool exited;
    int32_t code;
} webview_delivery_t;

static void webview_deliver(void* ctx) {
    webview_delivery_t* delivery = ctx;
    webview_t* webview = delivery->webview;
    if(!webview->freed) {
        const webview_event_t event = {
            .type = delivery->type,
            .name = m_string_get_cstr(delivery->name),
            .value = m_string_get_cstr(delivery->value),
            .exited = delivery->exited,
            .code = delivery->code,
        };
        webview->callback(webview->ctx, webview, &event);
    }
    if(delivery->type == WEBVIEW_EVENT_CLOSED) {
        // Posted right before the thread ends
        plat_thread_join(webview->thread, NULL, PLAT_TIMEOUT_FOREVER);
        plat_proc_free(webview->proc);
        free(webview);
    }
    m_string_clear(delivery->name);
    m_string_clear(delivery->value);
    free(delivery);
}

static void webview_post(
    webview_t* webview,
    webview_event_type_t type,
    const char* name,
    const char* value,
    bool exited,
    int32_t code) {
    webview_delivery_t* delivery = malloc(sizeof(webview_delivery_t));
    *delivery = (webview_delivery_t){
        .webview = webview,
        .type = type,
        .exited = exited,
        .code = code,
    };
    m_string_init_set_cstr(delivery->name, name != NULL ? name : "");
    m_string_init_set_cstr(delivery->value, value != NULL ? value : "");
    plat_run_soon(webview_deliver, delivery);
}

static const char* webview_json_string(json_object* json, const char* key) {
    json_object* value;
    if(!json_object_object_get_ex(json, key, &value)) return NULL;
    if(!json_object_is_type(value, json_type_string)) return NULL;
    return json_object_get_string(value);
}

// Lines that aren't events are skipped, like Python skips ones that aren't JSON
static void webview_handle_line(webview_t* webview, const char* line) {
    json_object* json = json_tokener_parse(line);
    if(json == NULL || !json_object_is_type(json, json_type_object)) {
        PLAT_LOG_D(PFX, "Skipping output line: %s", line);
        json_object_put(json);
        return;
    }
    const char* event = webview_json_string(json, "event");
    const char* name = webview_json_string(json, "name");
    const char* value = webview_json_string(json, "value");
    const char* url = webview_json_string(json, "url");
    if(event == NULL) {
        PLAT_LOG_D(PFX, "Skipping output line: %s", line);
    } else if(strcmp(event, "cookie") == 0 && name != NULL && value != NULL) {
        webview_post(webview, WEBVIEW_EVENT_COOKIE, name, value, false, 0);
    } else if(strcmp(event, "title_found") == 0) {
        webview_post(webview, WEBVIEW_EVENT_TITLE_FOUND, NULL, NULL, false, 0);
    } else if(strcmp(event, "redirect") == 0 && url != NULL) {
        webview_post(webview, WEBVIEW_EVENT_REDIRECT, NULL, url, false, 0);
    } else if(strcmp(event, "user_agent") == 0 && value != NULL) {
        webview_post(webview, WEBVIEW_EVENT_USER_AGENT, NULL, value, false, 0);
    } else {
        PLAT_LOG_D(PFX, "Unknown event: %s", line);
    }
    json_object_put(json);
}

static plat_thread_result_t webview_thread(void* ctx) {
    webview_t* webview = ctx;
    m_string_t buffer;
    m_string_init(buffer);
    char chunk[4096];
    int64_t got;
    while((got = plat_proc_read(webview->proc, chunk, sizeof(chunk))) > 0) {
        m_string_cat_printf(buffer, "%.*s", (int)got, chunk);
        size_t end;
        while((end = m_string_search_char(buffer, '\n')) != M_STRING_FAILURE) {
            m_string_t line;
            m_string_init_set(line, buffer);
            m_string_left(line, end);
            m_string_right(buffer, end + 1);
            webview_handle_line(webview, m_string_get_cstr(line));
            m_string_clear(line);
        }
    }
    m_string_clear(buffer);

    int32_t code = 0;
    const bool exited = plat_proc_wait(webview->proc, WEBVIEW_EXIT_WAIT_MS, &code);
    PLAT_LOG_D(
        PFX,
        "Process %lld %s with code %d",
        (long long)plat_proc_pid(webview->proc),
        exited ? "exited" : "detached",
        code);
    webview_post(webview, WEBVIEW_EVENT_CLOSED, NULL, NULL, exited, code);
    return 0;
}

static void webview_json_add_string(json_object* json, const char* key, const char* value) {
    if(value != NULL) json_object_object_add(json, key, json_object_new_string(value));
}

static const char* webview_action_name(webview_action_t action) {
    switch(action) {
    case WEBVIEW_ACTION_OPEN:
        return "open";
    case WEBVIEW_ACTION_COOKIES:
        return "cookies";
    case WEBVIEW_ACTION_REDIRECT:
        return "redirect";
    case WEBVIEW_ACTION_USER_AGENT:
        return "user_agent";
    }
    return "open";
}

static const char* webview_proxy_name(net_proxy_t proxy) {
    switch(proxy) {
    case NET_PROXY_SOCKS4:
        return "socks4";
    case NET_PROXY_SOCKS5:
        return "socks5";
    case NET_PROXY_HTTP:
        return "http";
    case NET_PROXY_NONE:
        break;
    }
    return NULL;
}

static json_object* webview_json_pair(int32_t a, int32_t b) {
    json_object* pair = json_object_new_array_ext(2);
    json_object_array_add(pair, json_object_new_int(a));
    json_object_array_add(pair, json_object_new_int(b));
    return pair;
}

void webview_config(const webview_params_t* params, m_string_ptr out) {
    json_object* json = json_object_new_object();
    webview_json_add_string(json, "action", webview_action_name(params->action));
    webview_json_add_string(json, "url", params->url);
    webview_json_add_string(json, "title", params->title);
    if(params->width > 0 && params->height > 0) {
        json_object_object_add(json, "size", webview_json_pair(params->width, params->height));
    }
    if(params->has_pos) {
        json_object_object_add(json, "pos", webview_json_pair(params->x, params->y));
    }
    json_object_object_add(json, "buttons", json_object_new_boolean(params->buttons));
    json_object_object_add(json, "extension", json_object_new_boolean(params->extension));
    webview_json_add_string(json, "rpc_url", params->rpc_url);
    json_object_object_add(json, "private", json_object_new_boolean(params->private_profile));
    json_object_object_add(json, "debug", json_object_new_boolean(params->debug));
    json_object_object_add(json, "software", json_object_new_boolean(params->software));

    if(params->cookies_url != NULL && params->cookies_count > 0) {
        json_object* cookies = json_object_new_object();
        json_object* values = json_object_new_object();
        for(size_t i = 0; i < params->cookies_count; i++) {
            json_object_object_add(
                values,
                params->cookies[i].name,
                json_object_new_string(params->cookies[i].value));
        }
        webview_json_add_string(cookies, "url", params->cookies_url);
        json_object_object_add(cookies, "values", values);
        json_object_object_add(json, "cookies", cookies);
    }

    webview_json_add_string(json, "title_search", params->title_search);
    webview_json_add_string(json, "xpath", params->xpath);
    webview_json_add_string(json, "css", params->css);

    const char* proxy_type = webview_proxy_name(params->proxy);
    if(proxy_type != NULL) {
        json_object* proxy = json_object_new_object();
        webview_json_add_string(proxy, "type", proxy_type);
        webview_json_add_string(proxy, "host", params->proxy_host);
        json_object_object_add(proxy, "port", json_object_new_int(params->proxy_port));
        webview_json_add_string(proxy, "username", params->proxy_username);
        webview_json_add_string(proxy, "password", params->proxy_password);
        json_object_object_add(json, "proxy", proxy);
    }

    json_object* style = json_object_new_object();
    webview_json_add_string(style, "bg", params->style_bg);
    webview_json_add_string(style, "accent", params->style_accent);
    webview_json_add_string(style, "text", params->style_text);
    webview_json_add_string(style, "text_dim", params->style_text_dim);
    json_object_object_add(
        style,
        "corner_radius",
        json_object_new_int(params->style_corner_radius));
    json_object_object_add(json, "style", style);

    // Plain keeps it on one line
    m_string_set_cstr(out, json_object_to_json_string_ext(json, JSON_C_TO_STRING_PLAIN));
    json_object_put(json);
}

webview_t* webview_start(
    const char* exe,
    const webview_params_t* params,
    webview_callback_t callback,
    void* ctx) {
    plat_assert(callback != NULL);
    // Config on stdin instead of the arguments like Python, cookies and proxy passwords would be
    // visible to other processes there
    const char* argv[] = {exe, NULL};
    plat_proc_t* proc = plat_proc_spawn(&(plat_proc_params_t){
        .argv = argv,
        .pipe_stdin = true,
        .pipe_stdout = true,
    });
    if(proc == NULL) {
        PLAT_LOG_W(PFX, "Couldn't start %s: %s", exe, strerror(errno));
        return NULL;
    }
    m_string_t config;
    m_string_init(config);
    webview_config(params, config);
    m_string_push_back(config, '\n');
    // Only fails if it already exited, which the reader thread reports
    plat_proc_write(proc, m_string_get_cstr(config), m_string_size(config));
    m_string_clear(config);

    webview_t* webview = malloc(sizeof(webview_t));
    *webview = (webview_t){
        .proc = proc,
        .callback = callback,
        .ctx = ctx,
    };
    webview->thread = plat_thread_start("webview", webview_thread, webview, WEBVIEW_THREAD_STACK);
    PLAT_LOG_D(
        PFX,
        "Started %s for %s as process %lld",
        webview_action_name(params->action),
        params->url != NULL ? params->url : "nothing",
        (long long)plat_proc_pid(proc));
    return webview;
}

void webview_detach(webview_t* webview) {
    plat_assert(!webview->freed);
    if(webview->detached) return;
    webview->detached = true;
    static const char message[] = "{\"detach\":true}\n";
    plat_proc_write(webview->proc, message, sizeof(message) - 1);
    plat_proc_close_stdin(webview->proc);
}

void webview_free(webview_t* webview) {
    plat_assert(!webview->freed);
    webview->freed = true;
    plat_proc_close_stdin(webview->proc);
}
