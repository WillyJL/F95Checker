#include "_app.h"

#include <json-c/json.h>

#define PFX "Notifs"

// Like Python, the response body shown is cut to this many characters
#define APP_NOTIFS_BODY_MAX 10000

typedef struct {
    // After logging in, like Python's retry argument
    bool retry;
} app_notifs_t;

static void app_notifs_end(app_t* app, app_notifs_t* notifs, msgbox_t* msgbox) {
    free(notifs);
    if(msgbox != NULL) {
        app_msgbox_push(app, msgbox);
        app->refresh.failed = true;
    }
    app_refresh_end(app);
}

// Python's error for anything unexpected, without the traceback
static msgbox_t* app_notifs_error(const char* error, const net_response_t* response) {
    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_ERROR,
        "Notifs check error",
        "Something went wrong checking your unread notifications:\n");
    m_string_cat_printf(
        msgbox->message,
        "%s\n\nClick below to see the response body.\n"
        "Please submit a bug report on F95zone or GitHub including it.",
        error);
    const size_t size = MIN(m_bstring_size(response->body), (size_t)APP_NOTIFS_BODY_MAX);
    m_string_set_cstr(msgbox->more, "Response body:\n");
    if(size > 0) {
        m_string_cat_printf(
            msgbox->more,
            "%.*s",
            (int)size,
            (const char*)m_bstring_view(response->body, 0, size));
    }
    return msgbox;
}

static void app_notifs_request(app_t* app, app_notifs_t* notifs);

static void app_notifs_logged_in(app_t* app, void* ctx, app_f95zone_login_t result) {
    app_notifs_t* notifs = ctx;
    // Cancelled while the login window was open, it can't be closed from here
    if(app->refresh.failed) {
        app_notifs_end(app, notifs, NULL);
        return;
    }
    switch(result) {
    case APP_F95ZONE_LOGIN_OK:
        notifs->retry = true;
        app_notifs_request(app, notifs);
        break;
    case APP_F95ZONE_LOGIN_FAILED:
        // Python gives up quietly, and the refresh still counts as successful
        PLAT_LOG_I(PFX, "Not logged in, skipped");
        app_notifs_end(app, notifs, NULL);
        break;
    case APP_F95ZONE_LOGIN_ERROR:
        // Already told the user
        app->refresh.failed = true;
        app_notifs_end(app, notifs, NULL);
        break;
    }
}

static void app_notifs_done(app_t* app, void* ctx, net_response_t* response) {
    app_notifs_t* notifs = ctx;
    if(response->error == NET_ERROR_CANCELLED) {
        app->refresh.failed = true;
        app_notifs_end(app, notifs, NULL);
        return;
    }
    if(response->error != NET_ERROR_NONE) {
        app_notifs_end(app, notifs, net_response_msgbox(response));
        return;
    }
    const f95zone_result_t result = f95zone_classify(response->body);
    if(result != F95ZONE_RESULT_OK) {
        msgbox_t* msgbox = f95zone_result_msgbox(result, response->body);
        // Captchas are silent, the user was already asked to solve it
        app->refresh.failed = true;
        app_notifs_end(app, notifs, msgbox);
        return;
    }

    m_string_t body;
    m_string_init(body);
    m_string_set_cstrn(
        body,
        (const char*)m_bstring_view(response->body, 0, m_bstring_size(response->body)),
        m_bstring_size(response->body));
    json_tokener* tokener = json_tokener_new();
    json_object* json = json_tokener_parse_ex(
        tokener,
        m_string_get_cstr(body),
        (int)m_string_size(body));
    const enum json_tokener_error json_error = json_tokener_get_error(tokener);
    json_tokener_free(tokener);
    m_string_clear(body);
    if(json == NULL || json_error != json_tokener_success) {
        json_object_put(json);
        app_notifs_end(
            app,
            notifs,
            app_notifs_error(
                json_error != json_tokener_success ? json_tokener_error_desc(json_error) :
                                                     "Empty response",
                response));
        return;
    }

    int64_t alerts = 0;
    int64_t inbox = 0;
    switch(f95zone_notifs_parse(json, &alerts, &inbox)) {
    case F95ZONE_NOTIFS_OK:
        break;
    case F95ZONE_NOTIFS_NO_VISITOR:
        if(notifs->retry) {
            msgbox_t* msgbox = msgbox_init(
                MSGBOX_LEVEL_ERROR,
                "Notifs check error",
                "The F95zone notification endpoint returned an unknown response");
            m_string_set_cstr(
                msgbox->more,
                json_object_to_json_string_ext(json, JSON_C_TO_STRING_PRETTY));
            json_object_put(json);
            app_notifs_end(app, notifs, msgbox);
            return;
        }
        json_object_put(json);
        app_f95zone_assert_login(app, true, app_notifs_logged_in, notifs);
        return;
    case F95ZONE_NOTIFS_INVALID:
        json_object_put(json);
        app_notifs_end(app, notifs, app_notifs_error("Invalid notification counts", response));
        return;
    }
    json_object_put(json);

    app_refresh_t* refresh = &app->refresh;
    refresh->progress++;
    refresh->notifs_alerts = alerts;
    refresh->notifs_inbox = inbox;
    refresh->notifs_generation++;
    PLAT_LOG_D(PFX, "%" PRId64 " alerts, %" PRId64 " direct messages", alerts, inbox);
    app_notifs_end(app, notifs, NULL);
}

static void app_notifs_request(app_t* app, app_notifs_t* notifs) {
    m_string_t url;
    m_string_init_printf(
        url,
        "%s/direct-messages/popup?_xfResponseType=json",
        app_f95zone_host(app));
    app_f95zone_request(
        app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .refresh = true,
            .done = app_notifs_done,
            .ctx = notifs,
        });
    m_string_clear(url);
}

void app_notifs_run(app_t* app) {
    app->refresh.notifs = false;
    app->refresh.notifs_running = true;
    app_notifs_t* notifs = malloc(sizeof(app_notifs_t));
    *notifs = (app_notifs_t){};
    app_notifs_request(app, notifs);
}

bool app_notifs_check(app_t* app) {
    app_refresh_t* refresh = &app->refresh;
    if(refresh->active) return false;
    refresh->active = true;
    refresh->library = false;
    refresh->full = false;
    refresh->failed = false;
    refresh->progress = 0;
    refresh->total = 1;
    PLAT_LOG_D(PFX, "Checking");
    app_notifs_run(app);
    return true;
}
