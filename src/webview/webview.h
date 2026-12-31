#pragma once

#include <plat/plat.h>

#include "net/net.h"

// Runs the integrated browser executable (webview/qt/webview.cpp), like Python's webview.start().
// The config goes as one JSON line on its stdin, events come back as JSON lines on its stdout.
// Only the main thread can call these, callbacks run on it too.
typedef struct webview_t webview_t;

typedef enum : uint8_t {
    // Browses a page
    WEBVIEW_ACTION_OPEN,
    // Reports every cookie set, and when the title contains title_search, then closes
    WEBVIEW_ACTION_COOKIES,
    // Clicks xpath or css until the page leaves the url's host, reports where it went
    WEBVIEW_ACTION_REDIRECT,
    // Reports the user agent and exits without a window
    WEBVIEW_ACTION_USER_AGENT,
} webview_action_t;

typedef struct {
    const char* name;
    const char* value;
} webview_cookie_t;

typedef struct {
    webview_action_t action;
    const char* url;
    // NULL follows the page title
    const char* title;
    // 0 for the default size, position only when has_pos
    int32_t width;
    int32_t height;
    bool has_pos;
    int32_t x;
    int32_t y;
    // The navigation bar, and the integrated extension that talks to the RPC server at rpc_url
    bool buttons;
    bool extension;
    const char* rpc_url;
    // Off the record profile instead of the persistent one
    bool private_profile;
    bool debug;
    // Without GPU acceleration
    bool software;

    // Set for cookies_url before loading the page
    const char* cookies_url;
    const webview_cookie_t* cookies;
    size_t cookies_count;

    const char* title_search;
    const char* xpath;
    const char* css;

    net_proxy_t proxy;
    const char* proxy_host;
    int32_t proxy_port;
    const char* proxy_username;
    const char* proxy_password;

    // "#rrggbb"
    const char* style_bg;
    const char* style_accent;
    const char* style_text;
    const char* style_text_dim;
    int32_t style_corner_radius;
} webview_params_t;

typedef enum : uint8_t {
    // name and value
    WEBVIEW_EVENT_COOKIE,
    WEBVIEW_EVENT_TITLE_FOUND,
    // value is the url
    WEBVIEW_EVENT_REDIRECT,
    // value
    WEBVIEW_EVENT_USER_AGENT,
    // Always the last one, the webview is freed once the callback returns. It exited with code,
    // or is still open if it was detached.
    WEBVIEW_EVENT_CLOSED,
} webview_event_type_t;

typedef struct {
    webview_event_type_t type;
    const char* name;
    const char* value;
    bool exited;
    int32_t code;
} webview_event_t;

typedef void (*webview_callback_t)(void* ctx, webview_t* webview, const webview_event_t* event);

// NULL with errno set if exe couldn't be started
webview_t* webview_start(
    const char* exe,
    const webview_params_t* params,
    webview_callback_t callback,
    void* ctx);

// It stays open when the app stops caring or exits, no more events but CLOSED come
void webview_detach(webview_t* webview);

// Closes it if not detached and stops the callbacks, cleaned up in the background. Not after
// CLOSED, it's gone by then.
void webview_free(webview_t* webview);

// Builds the config line written to its stdin, without the newline
void webview_config(const webview_params_t* params, m_string_ptr out);
