#include "_app.h"

#include <errno.h>
#include <string.h>

#define PFX "F95zone"

// Like Python's f95_ratelimit_forum, one request per second
#define APP_F95ZONE_FORUM_INTERVAL_MS  1000
// Python tries a ratelimited request 10 times, sleeping 5 seconds longer each time
#define APP_F95ZONE_RATELIMIT_RETRIES  10
#define APP_F95ZONE_RATELIMIT_STEP_MS  5000
// Python asks to solve a captcha for 2 minutes, then gives 2 more to solve it
#define APP_F95ZONE_CAPTCHA_TIMEOUT_MS (120 * 1000)
#define APP_F95ZONE_WEBVIEW_WIDTH      500
#define APP_F95ZONE_WEBVIEW_HEIGHT     720

typedef enum : uint8_t {
    APP_F95ZONE_REQUEST_WAITING_UA,
    APP_F95ZONE_REQUEST_ACTIVE,
    APP_F95ZONE_REQUEST_SLEEPING,
    APP_F95ZONE_REQUEST_CAPTCHA,
} app_f95zone_request_state_t;

struct app_f95zone_request_t {
    app_t* app;
    app_f95zone_request_state_t state;
    net_method_t method;
    m_string_t url;
    m_string_list_t headers;
    m_bstring_t body;
    bool refresh;
    // On the forum, not the /sam/ endpoints, uses its ratelimit, user agent and captchas
    bool forum;
    // Anywhere on F95zone, retried when ratelimited
    bool ratelimit;
    int32_t ratelimit_retries;
    int32_t ratelimit_sleep_ms;
    plat_time_ms_t wake_at;
    net_request_t* net;
    // The captcha page, given back if it isn't solved
    net_response_t held;
    app_f95zone_done_t done;
    void* ctx;
};

M_ARRAY_DEF(app_f95zone_request_array, app_f95zone_request_t*, M_PTR_OPLIST)
#define M_OPL_app_f95zone_request_array_t() M_ARRAY_OPLIST(app_f95zone_request_array, M_PTR_OPLIST)

typedef enum : uint8_t {
    APP_F95ZONE_UA_UNKNOWN,
    APP_F95ZONE_UA_FETCHING,
    APP_F95ZONE_UA_DONE,
} app_f95zone_ua_state_t;

typedef enum : uint8_t {
    APP_F95ZONE_CAPTCHA_NONE,
    APP_F95ZONE_CAPTCHA_PROMPT,
    APP_F95ZONE_CAPTCHA_SOLVING,
} app_f95zone_captcha_state_t;

typedef struct {
    // Of a refresh task, cancelled with it
    bool refresh;
    app_f95zone_login_done_t done;
    void* ctx;
} app_f95zone_login_waiter_t;

M_ARRAY_DEF(app_f95zone_login_waiters, app_f95zone_login_waiter_t, M_POD_OPLIST)
#define M_OPL_app_f95zone_login_waiters_t() M_ARRAY_OPLIST(app_f95zone_login_waiters, M_POD_OPLIST)

struct app_f95zone_t {
    app_f95zone_request_array_t requests;
    net_limit_t* forum_limit;
    size_t sleeping;
    bool stopping;
    // Tests make these short
    int32_t ratelimit_step_ms;
    int32_t captcha_timeout_ms;

    app_f95zone_ua_state_t ua_state;
    m_string_t ua;

    app_f95zone_captcha_state_t captcha_state;
    uint32_t captcha_prompt;
    plat_time_ms_t captcha_deadline;
    webview_t* captcha_webview;
    cookie_dict_t captcha_cookies;
    bool captcha_solved;

    webview_t* login_webview;
    cookie_dict_t login_cookies;
    bool login_ok;
    app_f95zone_login_waiters_t login_waiters;
};

const char* app_f95zone_host(app_t* app) {
    return app->f95zone_host;
}

void app_f95zone_init(app_t* app) {
    app->f95zone_host = "https://" F95ZONE_DOMAIN;
    app->window_hidden = false;
    app_f95zone_t* f95zone = malloc(sizeof(app_f95zone_t));
    *f95zone = (app_f95zone_t){
        .forum_limit = net_limit_add(app->net, 0, APP_F95ZONE_FORUM_INTERVAL_MS),
        .ratelimit_step_ms = APP_F95ZONE_RATELIMIT_STEP_MS,
        .captcha_timeout_ms = APP_F95ZONE_CAPTCHA_TIMEOUT_MS,
    };
    app_f95zone_request_array_init(f95zone->requests);
    m_string_init(f95zone->ua);
    cookie_dict_init(f95zone->captcha_cookies);
    cookie_dict_init(f95zone->login_cookies);
    app_f95zone_login_waiters_init(f95zone->login_waiters);
    app->f95zone = f95zone;
}

static void app_f95zone_response_init(net_response_t* response) {
    *response = (net_response_t){};
    m_string_init(response->error_message);
    m_string_init(response->url);
    m_string_list_init(response->headers);
    m_bstring_init(response->body);
}

static void app_f95zone_response_clear(net_response_t* response) {
    m_string_clear(response->error_message);
    m_string_clear(response->url);
    m_string_list_clear(response->headers);
    m_bstring_clear(response->body);
}

static void app_f95zone_response_move(net_response_t* to, net_response_t* from) {
    to->error = from->error;
    to->status = from->status;
    m_string_swap(to->error_message, from->error_message);
    m_string_swap(to->url, from->url);
    m_string_list_swap(to->headers, from->headers);
    m_bstring_swap(to->body, from->body);
}

static void app_f95zone_request_free(app_f95zone_request_t* request) {
    m_string_clear(request->url);
    m_string_list_clear(request->headers);
    m_bstring_clear(request->body);
    app_f95zone_response_clear(&request->held);
    free(request);
}

// Takes it off the list first, the callback can submit more
static void app_f95zone_deliver(app_f95zone_request_t* request, net_response_t* response) {
    app_t* app = request->app;
    app_f95zone_request_array_ptr requests = app->f95zone->requests;
    for(size_t i = 0; i < app_f95zone_request_array_size(requests); i++) {
        if(*app_f95zone_request_array_get(requests, i) == request) {
            app_f95zone_request_array_erase(requests, i);
            break;
        }
    }
    request->done(app, request->ctx, response);
    app_f95zone_request_free(request);
}

static void app_f95zone_deliver_cancelled(app_f95zone_request_t* request) {
    net_response_t response;
    app_f95zone_response_init(&response);
    response.error = NET_ERROR_CANCELLED;
    m_string_set_cstr(response.error_message, "Cancelled");
    app_f95zone_deliver(request, &response);
    app_f95zone_response_clear(&response);
}

static void app_f95zone_captcha_join(app_t* app, app_f95zone_request_t* request);

static void app_f95zone_net_done(void* ctx, net_response_t* response) {
    app_f95zone_request_t* request = ctx;
    app_t* app = request->app;
    app_f95zone_t* f95zone = app->f95zone;
    request->net = NULL;
    if(response->error == NET_ERROR_NONE && request->ratelimit && request->ratelimit_retries > 1 &&
       (response->status == 429 || f95zone_is_rate_limit(response->body))) {
        request->ratelimit_retries--;
        request->ratelimit_sleep_ms += f95zone->ratelimit_step_ms;
        request->wake_at = plat_time_get_mono_ms() + request->ratelimit_sleep_ms;
        request->state = APP_F95ZONE_REQUEST_SLEEPING;
        f95zone->sleeping++;
        PLAT_LOG_D(
            PFX,
            "Ratelimited, retrying %s in %d ms",
            m_string_get_cstr(request->url),
            request->ratelimit_sleep_ms);
        return;
    }
    if(response->error == NET_ERROR_NONE && request->forum && !app->window_hidden &&
       !f95zone->stopping && f95zone_is_captcha(response->body)) {
        app_f95zone_response_move(&request->held, response);
        app_f95zone_captcha_join(app, request);
        return;
    }
    app_f95zone_deliver(request, response);
}

static void app_f95zone_submit(app_t* app, app_f95zone_request_t* request) {
    app_f95zone_t* f95zone = app->f95zone;
    request->state = APP_F95ZONE_REQUEST_ACTIVE;
    const size_t headers_count = m_string_list_size(request->headers) / 2;
    net_header_t* headers = calloc(headers_count + 1, sizeof(net_header_t));
    size_t count = 0;
    m_string_list_it_t it;
    for(m_string_list_it(it, request->headers); !m_string_list_end_p(it); m_string_list_next(it)) {
        headers[count].name = m_string_get_cstr(*m_string_list_cref(it));
        m_string_list_next(it);
        headers[count].value = m_string_get_cstr(*m_string_list_cref(it));
        count++;
    }
    if(request->forum && !m_string_empty_p(f95zone->ua)) {
        headers[count++] = (net_header_t){"User-Agent", m_string_get_cstr(f95zone->ua)};
    }
    request->net = net_submit(
        app->net,
        &(net_request_params_t){
            .method = request->method,
            .url = m_string_get_cstr(request->url),
            .headers = headers,
            .headers_count = count,
            .cookies = &app->cookies,
            .body = m_bstring_empty_p(request->body) ?
                        NULL :
                        m_bstring_view(request->body, 0, m_bstring_size(request->body)),
            .body_size = m_bstring_size(request->body),
            .limit = request->forum ? f95zone->forum_limit : NULL,
            .done = app_f95zone_net_done,
            .ctx = request,
        });
    free(headers);
}

static void app_f95zone_ua_event(void* ctx, webview_t* webview, const webview_event_t* event) {
    UNUSED(webview);
    app_t* app = ctx;
    app_f95zone_t* f95zone = app->f95zone;
    if(event->type == WEBVIEW_EVENT_USER_AGENT) {
        m_string_set_cstr(f95zone->ua, event->value);
        PLAT_LOG_D(PFX, "Forum user agent: %s", event->value);
        return;
    }
    if(event->type != WEBVIEW_EVENT_CLOSED) return;
    f95zone->ua_state = APP_F95ZONE_UA_DONE;
    for each(app_f95zone_request_t**, request, app_f95zone_request_array_t, f95zone->requests) {
        if((*request)->state == APP_F95ZONE_REQUEST_WAITING_UA) {
            app_f95zone_submit(app, *request);
        }
    }
}

// Like Python's get_user_agent(), the forum sees the same browser as the captcha and login
// windows. Asked once, the default one is kept if the integrated browser can't tell.
static void app_f95zone_ua_fetch(app_t* app) {
    app_f95zone_t* f95zone = app->f95zone;
    f95zone->ua_state = APP_F95ZONE_UA_FETCHING;
    webview_params_t params = {
        .action = WEBVIEW_ACTION_USER_AGENT,
        .private_profile = true,
    };
    m_string_t error;
    m_string_init(error);
    if(app_webview_start(app, &params, false, app_f95zone_ua_event, app, error) == NULL) {
        PLAT_LOG_D(PFX, "No user agent from the integrated browser: %s", m_string_get_cstr(error));
        f95zone->ua_state = APP_F95ZONE_UA_DONE;
    }
    m_string_clear(error);
}

app_f95zone_request_t* app_f95zone_request(app_t* app, const app_f95zone_params_t* params) {
    app_f95zone_t* f95zone = app->f95zone;
    const char* host = app_f95zone_host(app);
    const size_t host_len = strlen(host);
    app_f95zone_request_t* request = malloc(sizeof(app_f95zone_request_t));
    *request = (app_f95zone_request_t){
        .app = app,
        .method = params->method,
        .refresh = params->refresh,
        .ratelimit = strncmp(params->url, host, host_len) == 0,
        .ratelimit_retries = APP_F95ZONE_RATELIMIT_RETRIES,
        .done = params->done,
        .ctx = params->ctx,
    };
    request->forum = request->ratelimit && strncmp(params->url + host_len, "/sam/", 5) != 0;
    m_string_init_set_cstr(request->url, params->url);
    m_string_list_init(request->headers);
    for(size_t i = 0; i < params->headers_count; i++) {
        m_string_set_cstr(*m_string_list_push_back_new(request->headers), params->headers[i].name);
        m_string_set_cstr(*m_string_list_push_back_new(request->headers), params->headers[i].value);
    }
    m_bstring_init(request->body);
    if(params->body_size > 0) {
        m_bstring_push_back_bytes(request->body, params->body_size, params->body);
    }
    app_f95zone_response_init(&request->held);
    app_f95zone_request_array_push_back(f95zone->requests, request);
    PLAT_LOG_T(PFX, "Requesting %s", params->url);

    if(request->forum && f95zone->ua_state != APP_F95ZONE_UA_DONE) {
        request->state = APP_F95ZONE_REQUEST_WAITING_UA;
        if(f95zone->ua_state == APP_F95ZONE_UA_UNKNOWN) {
            app_f95zone_ua_fetch(app);
        }
        if(f95zone->ua_state != APP_F95ZONE_UA_DONE) return request;
    }
    app_f95zone_submit(app, request);
    return request;
}

void app_f95zone_cancel(app_t* app, app_f95zone_request_t* request) {
    app_f95zone_t* f95zone = app->f95zone;
    switch(request->state) {
    case APP_F95ZONE_REQUEST_ACTIVE:
        // Delivered as cancelled by the network
        net_cancel(request->net);
        return;
    case APP_F95ZONE_REQUEST_SLEEPING:
        f95zone->sleeping--;
        break;
    case APP_F95ZONE_REQUEST_WAITING_UA:
    case APP_F95ZONE_REQUEST_CAPTCHA:
        break;
    }
    app_f95zone_deliver_cancelled(request);
}

static void app_f95zone_login_cancel_refresh(app_t* app);
static void app_f95zone_captcha_cancel_unused(app_t* app);

void app_f95zone_cancel_refresh(app_t* app) {
    // Copied, cancelling takes them off the list
    app_f95zone_request_array_t requests;
    app_f95zone_request_array_init_set(requests, app->f95zone->requests);
    for each(app_f95zone_request_t**, request, app_f95zone_request_array_t, requests) {
        if((*request)->refresh) app_f95zone_cancel(app, *request);
    }
    app_f95zone_request_array_clear(requests);
    app_f95zone_login_cancel_refresh(app);
    app_f95zone_captcha_cancel_unused(app);
}

void app_f95zone_set_waits(
    app_t* app,
    int32_t ratelimit_step_ms,
    int32_t captcha_timeout_ms,
    int32_t forum_interval_ms) {
    app->f95zone->ratelimit_step_ms = ratelimit_step_ms;
    app->f95zone->captcha_timeout_ms = captcha_timeout_ms;
    net_limit_set(app->f95zone->forum_limit, 0, forum_interval_ms);
}

// Like Python, also when forum requests queue up for its limit of one a second
bool app_f95zone_ratelimited(app_t* app) {
    const app_f95zone_t* f95zone = app->f95zone;
    if(f95zone->sleeping > 0) return true;
    size_t forum = 0;
    for each(app_f95zone_request_t**, request, app_f95zone_request_array_t, f95zone->requests) {
        if((*request)->forum && (*request)->state == APP_F95ZONE_REQUEST_ACTIVE) forum++;
    }
    return forum > 1;
}

// Captchas, one prompt for all the requests that hit one instead of one each like Python

static void app_f95zone_captcha_join(app_t* app, app_f95zone_request_t* request) {
    app_f95zone_t* f95zone = app->f95zone;
    request->state = APP_F95ZONE_REQUEST_CAPTCHA;
    if(f95zone->captcha_state != APP_F95ZONE_CAPTCHA_NONE) return;
    PLAT_LOG_I(PFX, "Hit a captcha");
    f95zone->captcha_state = APP_F95ZONE_CAPTCHA_PROMPT;
    f95zone->captcha_prompt++;
    f95zone->captcha_deadline = plat_time_get_mono_ms() + f95zone->captcha_timeout_ms;
}

// Solved ones are requested again, the others get the captcha page and fail like in Python
static void app_f95zone_captcha_finish(app_t* app, bool solved) {
    app_f95zone_t* f95zone = app->f95zone;
    f95zone->captcha_state = APP_F95ZONE_CAPTCHA_NONE;
    f95zone->captcha_webview = NULL;
    PLAT_LOG_I(PFX, "Captcha %s", solved ? "solved" : "not solved");
    app_f95zone_request_array_t requests;
    app_f95zone_request_array_init_set(requests, f95zone->requests);
    for each(app_f95zone_request_t**, request, app_f95zone_request_array_t, requests) {
        if((*request)->state != APP_F95ZONE_REQUEST_CAPTCHA) continue;
        if(solved) {
            app_f95zone_response_clear(&(*request)->held);
            app_f95zone_response_init(&(*request)->held);
            app_f95zone_submit(app, *request);
        } else {
            net_response_t response;
            app_f95zone_response_init(&response);
            app_f95zone_response_move(&response, &(*request)->held);
            app_f95zone_deliver(*request, &response);
            app_f95zone_response_clear(&response);
        }
    }
    app_f95zone_request_array_clear(requests);
}

// Nothing waits for it after cancelling a refresh, the prompt or window goes away
static void app_f95zone_captcha_cancel_unused(app_t* app) {
    app_f95zone_t* f95zone = app->f95zone;
    if(f95zone->captcha_state == APP_F95ZONE_CAPTCHA_NONE) return;
    for each(app_f95zone_request_t**, request, app_f95zone_request_array_t, f95zone->requests) {
        if((*request)->state == APP_F95ZONE_REQUEST_CAPTCHA) return;
    }
    PLAT_LOG_I(PFX, "Captcha cancelled");
    if(f95zone->captcha_webview != NULL) app_webview_close(app, f95zone->captcha_webview);
    f95zone->captcha_webview = NULL;
    f95zone->captcha_state = APP_F95ZONE_CAPTCHA_NONE;
}

uint32_t app_f95zone_captcha_prompt(app_t* app) {
    const app_f95zone_t* f95zone = app->f95zone;
    return f95zone->captcha_state == APP_F95ZONE_CAPTCHA_PROMPT ? f95zone->captcha_prompt : 0;
}

static void app_f95zone_captcha_event(void* ctx, webview_t* webview, const webview_event_t* event) {
    UNUSED(webview);
    app_t* app = ctx;
    app_f95zone_t* f95zone = app->f95zone;
    switch(event->type) {
    case WEBVIEW_EVENT_COOKIE: {
        m_string_t name;
        m_string_t value;
        m_string_init_set_cstr(name, event->name);
        m_string_init_set_cstr(value, event->value);
        cookie_dict_set_at(f95zone->captcha_cookies, name, value);
        m_string_clear(name);
        m_string_clear(value);
        break;
    }
    case WEBVIEW_EVENT_TITLE_FOUND:
        // It closes itself
        f95zone->captcha_solved = true;
        break;
    case WEBVIEW_EVENT_CLOSED:
        app_cookies_set(app, f95zone->captcha_cookies);
        app_f95zone_captcha_finish(app, f95zone->captcha_solved);
        break;
    case WEBVIEW_EVENT_REDIRECT:
    case WEBVIEW_EVENT_USER_AGENT:
        break;
    }
}

void app_f95zone_captcha_answer(app_t* app, uint32_t prompt, bool solve) {
    app_f95zone_t* f95zone = app->f95zone;
    if(f95zone->captcha_state != APP_F95ZONE_CAPTCHA_PROMPT || prompt != f95zone->captcha_prompt) {
        return;
    }
    if(!solve) {
        app_f95zone_captcha_finish(app, false);
        return;
    }
    // Like Python's cloudflare_captcha(), done once the page title is the forum's again
    webview_params_t params = {
        .action = WEBVIEW_ACTION_COOKIES,
        .url = app_f95zone_host(app),
        .title = "F95Checker: Solve Cloudflare Captcha",
        .width = APP_F95ZONE_WEBVIEW_WIDTH,
        .height = APP_F95ZONE_WEBVIEW_HEIGHT,
        .private_profile = true,
        .title_search = "F95zone",
    };
    cookie_dict_set(f95zone->captcha_cookies, app->cookies);
    f95zone->captcha_solved = false;
    m_string_t error;
    m_string_init(error);
    f95zone->captcha_webview = app_webview_start(
        app,
        &params,
        true,
        app_f95zone_captcha_event,
        app,
        error);
    if(f95zone->captcha_webview == NULL) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Captcha window failure",
            "Something went wrong with the captcha window subprocess:\n");
        m_string_cat_printf(
            msgbox->message,
            "%s\n\nThe console output might contain more information.\n"
            "Please submit a bug report on F95zone or GitHub including this file.",
            m_string_get_cstr(error));
        app_msgbox_push(app, msgbox);
        app_f95zone_captcha_finish(app, false);
    } else {
        f95zone->captcha_state = APP_F95ZONE_CAPTCHA_SOLVING;
        f95zone->captcha_deadline = plat_time_get_mono_ms() + f95zone->captcha_timeout_ms;
    }
    m_string_clear(error);
}

void app_tick(app_t* app) {
    app_f95zone_t* f95zone = app->f95zone;
    const plat_time_ms_t now = plat_time_get_mono_ms();
    if(f95zone->sleeping > 0) {
        for each(app_f95zone_request_t**, request, app_f95zone_request_array_t, f95zone->requests) {
            if((*request)->state == APP_F95ZONE_REQUEST_SLEEPING && now >= (*request)->wake_at) {
                f95zone->sleeping--;
                app_f95zone_submit(app, *request);
            }
        }
    }
    if(f95zone->captcha_state != APP_F95ZONE_CAPTCHA_NONE && now >= f95zone->captcha_deadline) {
        // Unanswered or unsolved, Python keeps no cookies of a captcha window that timed out
        PLAT_LOG_I(PFX, "Captcha timed out");
        if(f95zone->captcha_webview != NULL) app_webview_close(app, f95zone->captcha_webview);
        app_f95zone_captcha_finish(app, false);
    }
}

// Login

// Taken off first, the callbacks can log in again
static void app_f95zone_login_done_all(app_t* app, app_f95zone_login_t result) {
    app_f95zone_login_waiters_t waiters;
    app_f95zone_login_waiters_init_move(waiters, app->f95zone->login_waiters);
    app_f95zone_login_waiters_init(app->f95zone->login_waiters);
    for each(app_f95zone_login_waiter_t*, waiter, app_f95zone_login_waiters_t, waiters) {
        waiter->done(app, waiter->ctx, result);
    }
    app_f95zone_login_waiters_clear(waiters);
}

static void app_f95zone_login_finish(app_t* app) {
    app_f95zone_t* f95zone = app->f95zone;
    f95zone->login_webview = NULL;
    app_cookies_set(app, f95zone->login_cookies);
    const app_f95zone_login_t result = f95zone->login_ok ? APP_F95ZONE_LOGIN_OK :
                                                           APP_F95ZONE_LOGIN_FAILED;
    PLAT_LOG_I(PFX, "Login %s", f95zone->login_ok ? "done" : "window closed");
    app_f95zone_login_done_all(app, result);
}

static void app_f95zone_login_event(void* ctx, webview_t* webview, const webview_event_t* event) {
    app_t* app = ctx;
    app_f95zone_t* f95zone = app->f95zone;
    if(event->type == WEBVIEW_EVENT_CLOSED) {
        app_f95zone_login_finish(app);
        return;
    }
    if(event->type != WEBVIEW_EVENT_COOKIE) return;
    m_string_t name;
    m_string_t value;
    m_string_init_set_cstr(name, event->name);
    m_string_init_set_cstr(value, event->value);
    // A stale xf_user already set must not count as logged in, like Python
    const m_string_t* old = cookie_dict_get(f95zone->login_cookies, name);
    const bool logged_in = strcmp(event->name, "xf_user") == 0 &&
                           (old == NULL || !m_string_equal_p(*old, value));
    cookie_dict_set_at(f95zone->login_cookies, name, value);
    m_string_clear(name);
    m_string_clear(value);
    if(logged_in) {
        f95zone->login_ok = true;
        app_webview_close(app, webview);
        app_f95zone_login_finish(app);
    }
}

void app_f95zone_login(app_t* app, bool refresh, app_f95zone_login_done_t done, void* ctx) {
    app_f95zone_t* f95zone = app->f95zone;
    app_f95zone_login_waiters_push_back(
        f95zone->login_waiters,
        (app_f95zone_login_waiter_t){.refresh = refresh, .done = done, .ctx = ctx});
    if(f95zone->login_webview != NULL) return;

    m_string_t url;
    m_string_init_printf(url, "%s/login/", app_f95zone_host(app));
    webview_params_t params = {
        .action = WEBVIEW_ACTION_COOKIES,
        .url = m_string_get_cstr(url),
        .title = "F95Checker: Login to F95zone",
        .width = APP_F95ZONE_WEBVIEW_WIDTH,
        .height = APP_F95ZONE_WEBVIEW_HEIGHT,
        .private_profile = true,
    };
    cookie_dict_set(f95zone->login_cookies, app->cookies);
    f95zone->login_ok = false;
    m_string_t error;
    m_string_init(error);
    f95zone->login_webview = app_webview_start(
        app,
        &params,
        true,
        app_f95zone_login_event,
        app,
        error);
    if(f95zone->login_webview == NULL) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Login window failure",
            "Something went wrong with the login window subprocess:\n");
        m_string_cat_printf(
            msgbox->message,
            "%s\n\nThe console output might contain more information.\n"
            "Please submit a bug report on F95zone or GitHub including this file.",
            m_string_get_cstr(error));
        app_msgbox_push(app, msgbox);
        app_f95zone_login_done_all(app, APP_F95ZONE_LOGIN_ERROR);
    } else {
        PLAT_LOG_I(PFX, "Logging in");
    }
    m_string_clear(error);
    m_string_clear(url);
}

// Refresh waiters are told it was cancelled, the window is closed when no others wait for it.
// Like cancelling in Python, the cookies aren't saved then.
static void app_f95zone_login_cancel_refresh(app_t* app) {
    app_f95zone_t* f95zone = app->f95zone;
    if(f95zone->login_webview == NULL) return;
    app_f95zone_login_waiters_t cancelled;
    app_f95zone_login_waiters_init(cancelled);
    for(size_t i = 0; i < app_f95zone_login_waiters_size(f95zone->login_waiters);) {
        const app_f95zone_login_waiter_t* waiter = app_f95zone_login_waiters_get(
            f95zone->login_waiters,
            i);
        if(waiter->refresh) {
            app_f95zone_login_waiters_push_back(cancelled, *waiter);
            app_f95zone_login_waiters_erase(f95zone->login_waiters, i);
        } else {
            i++;
        }
    }
    if(app_f95zone_login_waiters_empty_p(f95zone->login_waiters)) {
        PLAT_LOG_I(PFX, "Login cancelled");
        app_webview_close(app, f95zone->login_webview);
        f95zone->login_webview = NULL;
    }
    for each(app_f95zone_login_waiter_t*, waiter, app_f95zone_login_waiters_t, cancelled) {
        waiter->done(app, waiter->ctx, APP_F95ZONE_LOGIN_CANCELLED);
    }
    app_f95zone_login_waiters_clear(cancelled);
}

typedef struct {
    bool refresh;
    // Checked again after logging in
    bool second;
    app_f95zone_login_done_t done;
    void* ctx;
} app_f95zone_assert_t;

static void app_f95zone_assert_check(app_t* app, app_f95zone_assert_t* check);

static void app_f95zone_assert_end(
    app_t* app,
    app_f95zone_assert_t* check,
    app_f95zone_login_t result) {
    check->done(app, check->ctx, result);
    free(check);
}

static void app_f95zone_assert_logged_in(app_t* app, void* ctx, app_f95zone_login_t result) {
    app_f95zone_assert_t* check = ctx;
    if(result == APP_F95ZONE_LOGIN_CANCELLED) {
        app_f95zone_assert_end(app, check, result);
        return;
    }
    // Python checks again whatever the login window did
    check->second = true;
    app_f95zone_assert_check(app, check);
}

// Python's is_logged_in() and what assert_login() does with it
static void app_f95zone_assert_done(app_t* app, void* ctx, net_response_t* response) {
    app_f95zone_assert_t* check = ctx;
    if(response->error == NET_ERROR_CANCELLED) {
        app_f95zone_assert_end(app, check, APP_F95ZONE_LOGIN_CANCELLED);
        return;
    }
    if(response->error != NET_ERROR_NONE) {
        app_msgbox_push(app, net_response_msgbox(response));
        app_f95zone_assert_end(app, check, APP_F95ZONE_LOGIN_ERROR);
        return;
    }
    const f95zone_result_t result = f95zone_classify(response->body);
    if(result != F95ZONE_RESULT_OK) {
        msgbox_t* msgbox = f95zone_result_msgbox(result, response->body);
        if(msgbox != NULL) app_msgbox_push(app, msgbox);
        app_f95zone_assert_end(app, check, APP_F95ZONE_LOGIN_ERROR);
        return;
    }
    if(f95zone_is_logged_in(response->body)) {
        app_f95zone_assert_end(app, check, APP_F95ZONE_LOGIN_OK);
    } else if(check->second) {
        app_f95zone_assert_end(app, check, APP_F95ZONE_LOGIN_FAILED);
    } else {
        app_f95zone_login(app, check->refresh, app_f95zone_assert_logged_in, check);
    }
}

static void app_f95zone_assert_check(app_t* app, app_f95zone_assert_t* check) {
    m_string_t url;
    m_string_init_printf(url, "%s/sam/latest_alpha/", app_f95zone_host(app));
    app_f95zone_request(
        app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .refresh = check->refresh,
            .done = app_f95zone_assert_done,
            .ctx = check,
        });
    m_string_clear(url);
}

void app_f95zone_assert_login(app_t* app, bool refresh, app_f95zone_login_done_t done, void* ctx) {
    app_f95zone_assert_t* check = malloc(sizeof(app_f95zone_assert_t));
    *check = (app_f95zone_assert_t){.refresh = refresh, .done = done, .ctx = ctx};
    app_f95zone_assert_check(app, check);
}

void app_f95zone_stop(app_t* app) {
    app_f95zone_t* f95zone = app->f95zone;
    f95zone->stopping = true;
    // Freed with the other webviews already
    f95zone->captcha_webview = NULL;
    f95zone->captcha_state = APP_F95ZONE_CAPTCHA_NONE;
    if(f95zone->login_webview != NULL) {
        f95zone->login_webview = NULL;
        app_f95zone_login_done_all(app, APP_F95ZONE_LOGIN_CANCELLED);
    }
    // Active ones are given back cancelled by the network
    bool found;
    do {
        found = false;
        for each(app_f95zone_request_t**, request, app_f95zone_request_array_t, f95zone->requests) {
            if((*request)->state != APP_F95ZONE_REQUEST_ACTIVE) {
                app_f95zone_cancel(app, *request);
                found = true;
                break;
            }
        }
    } while(found);
}

void app_f95zone_free(app_t* app) {
    app_f95zone_t* f95zone = app->f95zone;
    plat_assert(app_f95zone_request_array_empty_p(f95zone->requests));
    app_f95zone_request_array_clear(f95zone->requests);
    m_string_clear(f95zone->ua);
    cookie_dict_clear(f95zone->captcha_cookies);
    cookie_dict_clear(f95zone->login_cookies);
    app_f95zone_login_waiters_clear(f95zone->login_waiters);
    free(f95zone);
}

void app_f95zone_escape(const char* text, m_string_ptr out) {
    for(const char* c = text; *c != '\0'; c++) {
        if(isalnum((uint8_t)*c) || strchr("-._~", *c) != NULL) {
            m_string_push_back(out, *c);
        } else {
            m_string_cat_printf(out, "%%%02X", (uint8_t)*c);
        }
    }
}
