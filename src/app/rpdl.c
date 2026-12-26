#include "_app.h"

#include "downloads/downloads.h"

#define PFX "RPDL"

typedef void (*app_rpdl_login_done_t)(app_t* app, void* ctx, bool ok);

typedef struct {
    app_rpdl_login_done_t done;
    void* ctx;
} app_rpdl_waiter_t;
M_ARRAY_DEF(app_rpdl_waiter_array, app_rpdl_waiter_t, M_POD_OPLIST)
#define M_OPL_app_rpdl_waiter_array_t() M_ARRAY_OPLIST(app_rpdl_waiter_array, M_POD_OPLIST)

struct app_rpdl_t {
    app_rpdl_search_state_t search_state;
    // Bumped by each search, so late responses of older ones are ignored
    uint32_t search;
    rpdl_torrent_array_t results;
    net_request_t* search_request;

    // Waiting for a login
    app_rpdl_waiter_array_t waiters;
    uint32_t prompt;
    uint32_t prompts;
    net_request_t* login_request;
    m_string_t login_message;
    m_string_t register_message;
    bool registered;
};

void app_rpdl_init(app_t* app) {
    app_rpdl_t* rpdl = malloc(sizeof(app_rpdl_t));
    *rpdl = (app_rpdl_t){.search_state = APP_RPDL_SEARCH_NONE};
    rpdl_torrent_array_init(rpdl->results);
    app_rpdl_waiter_array_init(rpdl->waiters);
    m_string_init(rpdl->login_message);
    m_string_init(rpdl->register_message);
    app->rpdl = rpdl;
    app->rpdl_host = RPDL_HOST;
}

static void app_rpdl_login_done_all(app_t* app, bool ok);

void app_rpdl_free(app_t* app) {
    app_rpdl_t* rpdl = app->rpdl;
    plat_assert(rpdl->search_request == NULL && rpdl->login_request == NULL);
    // Nothing more is started while quitting
    app_rpdl_login_done_all(app, false);
    rpdl_torrent_array_clear(rpdl->results);
    app_rpdl_waiter_array_clear(rpdl->waiters);
    m_string_clear(rpdl->login_message);
    m_string_clear(rpdl->register_message);
    free(rpdl);
}

// JSON of a response, NULL with the user told why. Python's raise_rpdl_error() then json.loads().
static json_object* app_rpdl_response_json(app_t* app, net_response_t* response) {
    if(response->error != NET_ERROR_NONE) {
        if(response->error != NET_ERROR_CANCELLED) {
            app_msgbox_push(app, net_response_msgbox(response));
        }
        return NULL;
    }
    const void* body = m_bstring_view(response->body, 0, m_bstring_size(response->body));
    const size_t size = m_bstring_size(response->body);
    if(rpdl_is_downtime(body, size)) {
        app_msgbox_push(
            app,
            msgbox_init(
                MSGBOX_LEVEL_WARN,
                "Server downtime",
                "RPDL is currently unreachable,\nplease retry in a few minutes."));
        return NULL;
    }
    m_string_t text;
    m_string_init(text);
    m_string_set_cstrn(text, body, size);
    json_object* json = json_tokener_parse(m_string_get_cstr(text));
    m_string_clear(text);
    if(json == NULL) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_WARN,
            "Unknown response",
            "RPDL sent an unknown response.");
        const size_t shown = MIN(size, (size_t)10000);
        m_string_printf(msgbox->more, "%.*s", (int)shown, (const char*)body);
        app_msgbox_push(app, msgbox);
    }
    return json;
}

static void app_rpdl_unknown(app_t* app, net_response_t* response) {
    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_WARN,
        "Unknown response",
        "RPDL sent an unknown response.");
    const size_t shown = MIN(m_bstring_size(response->body), (size_t)10000);
    m_string_printf(
        msgbox->more,
        "%.*s",
        (int)shown,
        (const char*)m_bstring_view(response->body, 0, shown));
    app_msgbox_push(app, msgbox);
}

// Search

app_rpdl_search_state_t app_rpdl_search_state(app_t* app) {
    return app->rpdl->search_state;
}

const rpdl_torrent_array_t* app_rpdl_search_results(app_t* app) {
    return &app->rpdl->results;
}

static void app_rpdl_search_done(void* ctx, net_response_t* response) {
    app_t* app = ((void**)ctx)[0];
    const uint32_t search = (uint32_t)(uintptr_t)((void**)ctx)[1];
    free(ctx);
    app_rpdl_t* rpdl = app->rpdl;
    if(search != rpdl->search) return;
    rpdl->search_request = NULL;
    if(response->error == NET_ERROR_CANCELLED) {
        rpdl->search_state = APP_RPDL_SEARCH_NONE;
        return;
    }
    json_object* json = app_rpdl_response_json(app, response);
    if(json == NULL) {
        rpdl->search_state = APP_RPDL_SEARCH_FAILED;
        return;
    }
    if(!rpdl_search_results(json, rpdl->results)) {
        rpdl_torrent_array_reset(rpdl->results);
        app_rpdl_unknown(app, response);
        // Python leaves the popup searching, here it says it failed
        rpdl->search_state = APP_RPDL_SEARCH_FAILED;
    } else {
        PLAT_LOG_D(PFX, "%zu results", rpdl_torrent_array_size(rpdl->results));
        rpdl->search_state = APP_RPDL_SEARCH_DONE;
    }
    json_object_put(json);
}

void app_rpdl_search(app_t* app, const char* query) {
    app_rpdl_t* rpdl = app->rpdl;
    if(rpdl->search_request != NULL) {
        net_cancel(rpdl->search_request);
        rpdl->search_request = NULL;
    }
    rpdl->search++;
    rpdl->search_state = APP_RPDL_SEARCH_RUNNING;
    rpdl_torrent_array_reset(rpdl->results);
    m_string_t url;
    m_string_init_printf(url, "%s/api/torrents?search=", app->rpdl_host);
    app_query_escape(query, url);
    m_string_cat_cstr(url, "&sort=uploaded_DESC");
    void** ctx = malloc(2 * sizeof(void*));
    ctx[0] = app;
    ctx[1] = (void*)(uintptr_t)rpdl->search;
    PLAT_LOG_D(PFX, "Searching '%s'", query);
    rpdl->search_request = net_submit(
        app->net,
        &(net_request_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .done = app_rpdl_search_done,
            .ctx = ctx,
        });
    m_string_clear(url);
}

void app_rpdl_torrent_page(app_t* app, int64_t id, m_string_ptr out) {
    m_string_printf(out, "%s/torrent/%lld", app->rpdl_host, (long long)id);
}

// Login

uint32_t app_rpdl_login_prompt(app_t* app) {
    return app->rpdl->prompt;
}

bool app_rpdl_login_busy(app_t* app) {
    return app->rpdl->login_request != NULL;
}

const char* app_rpdl_login_message(app_t* app) {
    return m_string_get_cstr(app->rpdl->login_message);
}

const char* app_rpdl_register_message(app_t* app) {
    return m_string_get_cstr(app->rpdl->register_message);
}

bool app_rpdl_registered(app_t* app) {
    const bool registered = app->rpdl->registered;
    app->rpdl->registered = false;
    return registered;
}

static void app_rpdl_login_done_all(app_t* app, bool ok) {
    app_rpdl_t* rpdl = app->rpdl;
    rpdl->prompt = 0;
    // Waiters can add more while being told
    app_rpdl_waiter_array_t waiters;
    app_rpdl_waiter_array_init_move(waiters, rpdl->waiters);
    app_rpdl_waiter_array_init(rpdl->waiters);
    for each(const app_rpdl_waiter_t*, waiter, app_rpdl_waiter_array_t, waiters) {
        waiter->done(app, waiter->ctx, ok);
    }
    app_rpdl_waiter_array_clear(waiters);
}

static void app_rpdl_open_prompt(app_t* app) {
    app_rpdl_t* rpdl = app->rpdl;
    rpdl->prompt = ++rpdl->prompts;
    if(rpdl->prompt == 0) rpdl->prompt = ++rpdl->prompts;
}

static void app_rpdl_settings_reset(app_t* app) {
    settings_t* settings = app->settings;
    m_string_reset(settings->rpdl_username);
    m_string_reset(settings->rpdl_password);
    m_string_reset(settings->rpdl_token);
    app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_username);
    app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_password);
    app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_token);
}

// Tells the action, as the flags of the request's context
enum {
    APP_RPDL_LOGIN_RESET = 1 << 0,
    // The first try with the saved login before asking, like Python's login()
    APP_RPDL_LOGIN_SILENT = 1 << 1,
    APP_RPDL_REGISTER = 1 << 2,
};

static void app_rpdl_login_failed(app_t* app, uintptr_t flags) {
    // Python's login() fails without asking when the first try had an error
    if(flags & APP_RPDL_LOGIN_SILENT) app_rpdl_login_done_all(app, false);
}

static void app_rpdl_login_response(void* ctx, net_response_t* response) {
    app_t* app = ((void**)ctx)[0];
    const uintptr_t flags = (uintptr_t)((void**)ctx)[1];
    free(ctx);
    app_rpdl_t* rpdl = app->rpdl;
    rpdl->login_request = NULL;
    if(response->error == NET_ERROR_CANCELLED) return;
    const bool ok = response->error == NET_ERROR_NONE && response->status < 400 &&
                    !rpdl_is_downtime(
                        m_bstring_view(response->body, 0, m_bstring_size(response->body)),
                        m_bstring_size(response->body));
    // Python doesn't read the response of a registration that worked
    if((flags & APP_RPDL_REGISTER) && ok) {
        m_string_reset(rpdl->register_message);
        rpdl->registered = true;
        return;
    }
    json_object* json = app_rpdl_response_json(app, response);
    if(json == NULL) {
        app_rpdl_login_failed(app, flags);
        return;
    }
    settings_t* settings = app->settings;
    if(flags & APP_RPDL_REGISTER) {
        rpdl_error_message(json, rpdl->register_message);
    } else if(ok) {
        if(rpdl_login_result(json, settings->rpdl_username, settings->rpdl_token)) {
            app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_username);
            app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_token);
            m_string_reset(rpdl->login_message);
            PLAT_LOG_I(PFX, "Logged in");
            app_rpdl_login_done_all(app, true);
        } else {
            app_rpdl_unknown(app, response);
            app_rpdl_login_failed(app, flags);
        }
    } else {
        if(flags & APP_RPDL_LOGIN_RESET) app_rpdl_settings_reset(app);
        rpdl_error_message(json, rpdl->login_message);
        if(flags & APP_RPDL_LOGIN_SILENT) app_rpdl_open_prompt(app);
    }
    json_object_put(json);
}

static void app_rpdl_login_post(app_t* app, uintptr_t flags, json_object* body) {
    app_rpdl_t* rpdl = app->rpdl;
    m_string_t url;
    m_string_init_printf(
        url,
        "%s/api/user/%s",
        app->rpdl_host,
        flags & APP_RPDL_REGISTER ? "register" : "login");
    const char* text = json_object_to_json_string_ext(body, JSON_C_TO_STRING_PLAIN);
    const net_header_t headers[] = {{"Content-Type", "application/json"}};
    void** ctx = malloc(2 * sizeof(void*));
    ctx[0] = app;
    ctx[1] = (void*)flags;
    rpdl->login_request = net_submit(
        app->net,
        &(net_request_params_t){
            .method = NET_METHOD_POST,
            .url = m_string_get_cstr(url),
            .headers = headers,
            .headers_count = ARRAY_LEN(headers),
            .body = text,
            .body_size = strlen(text),
            .done = app_rpdl_login_response,
            .ctx = ctx,
        });
    json_object_put(body);
    m_string_clear(url);
}

// Python's do_login()
static void app_rpdl_login_start(app_t* app, uintptr_t flags) {
    app_rpdl_t* rpdl = app->rpdl;
    settings_t* settings = app->settings;
    if(rpdl->login_request != NULL) return;
    if(m_string_empty_p(settings->rpdl_username) || m_string_empty_p(settings->rpdl_password)) {
        m_string_set_cstr(rpdl->login_message, "Missing credentials");
        if(flags & APP_RPDL_LOGIN_SILENT) app_rpdl_open_prompt(app);
        return;
    }
    json_object* body = json_object_new_object();
    json_object_object_add(
        body,
        "login",
        json_object_new_string(m_string_get_cstr(settings->rpdl_username)));
    json_object_object_add(
        body,
        "password",
        json_object_new_string(m_string_get_cstr(settings->rpdl_password)));
    app_rpdl_login_post(app, flags, body);
}

void app_rpdl_login_submit(app_t* app) {
    app_rpdl_login_start(app, 0);
}

// Python's do_register()
void app_rpdl_register_submit(app_t* app, const char* confirm_password) {
    app_rpdl_t* rpdl = app->rpdl;
    settings_t* settings = app->settings;
    if(rpdl->login_request != NULL) return;
    if(m_string_empty_p(settings->rpdl_username) || m_string_empty_p(settings->rpdl_password) ||
       confirm_password[0] == '\0') {
        m_string_set_cstr(rpdl->register_message, "Missing credentials");
        return;
    }
    json_object* body = json_object_new_object();
    json_object_object_add(
        body,
        "username",
        json_object_new_string(m_string_get_cstr(settings->rpdl_username)));
    json_object_object_add(
        body,
        "password",
        json_object_new_string(m_string_get_cstr(settings->rpdl_password)));
    json_object_object_add(body, "confirm_password", json_object_new_string(confirm_password));
    app_rpdl_login_post(app, APP_RPDL_REGISTER, body);
}

void app_rpdl_login_cancel(app_t* app) {
    app_rpdl_t* rpdl = app->rpdl;
    if(rpdl->login_request != NULL) {
        net_cancel(rpdl->login_request);
        rpdl->login_request = NULL;
    }
    app_rpdl_login_done_all(app, false);
}

// Python's assert_login()
static void app_rpdl_assert_login(app_t* app, app_rpdl_login_done_t done, void* ctx) {
    app_rpdl_t* rpdl = app->rpdl;
    if(!m_string_empty_p(app->settings->rpdl_token)) {
        done(app, ctx, true);
        return;
    }
    app_rpdl_waiter_array_push_back(rpdl->waiters, (app_rpdl_waiter_t){.done = done, .ctx = ctx});
    // Others wait for the same login
    if(rpdl->prompt != 0 || rpdl->login_request != NULL) return;
    m_string_reset(rpdl->login_message);
    m_string_reset(rpdl->register_message);
    app_rpdl_login_start(app, APP_RPDL_LOGIN_RESET | APP_RPDL_LOGIN_SILENT);
}

// Torrents

typedef struct {
    app_t* app;
    int64_t id;
    bool save;
    int32_t tries;
} app_rpdl_torrent_t;

static void app_rpdl_torrent_next(app_t* app, app_rpdl_torrent_t* torrent);

static void app_rpdl_torrent_open(app_t* app, const char* path) {
    m_string_t error;
    m_string_init(error);
    if(!app_open_default(app, path, NULL, error)) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Open error",
            "Couldn't open the torrent file.");
        m_string_set(msgbox->more, error);
        app_msgbox_push(app, msgbox);
    }
    m_string_clear(error);
}

// Python's save_torrent_file() and open_torrent_file() once it's downloaded
static void app_rpdl_torrent_write(
    app_t* app,
    app_rpdl_torrent_t* torrent,
    const void* data,
    size_t size) {
    m_string_t path, error;
    m_string_init(path);
    m_string_init(error);
    bool written;
    if(torrent->save) {
        m_string_t name, file_name;
        m_string_init(name);
        m_string_init(file_name);
        if(!rpdl_torrent_name(data, size, name)) {
            m_string_printf(name, "%lld", (long long)torrent->id);
        }
        // Unlike Python, the name can't leave the downloads folder
        m_string_cat_cstr(name, ".torrent");
        if(!downloads_file_name(m_string_get_cstr(name), file_name)) {
            m_string_printf(file_name, "%lld.torrent", (long long)torrent->id);
        }
        plat_path_t* file = app_downloads_dir(app);
        plat_path_mkdir(file, true);
        plat_path_join(file, m_string_get_cstr(file_name));
        m_string_set_cstr(path, plat_path_cstr(file));
        written = plat_path_write_raw(file, data, size);
        if(!written) m_string_printf(error, "%s: %s", plat_path_cstr(file), strerror(errno));
        plat_path_free(file);
        m_string_clear(name);
        m_string_clear(file_name);
    } else {
        written = app_temp_file_write(app, ".torrent", data, size, path, error);
    }
    if(written) {
        PLAT_LOG_I(
            PFX,
            "Saved torrent %lld as %s",
            (long long)torrent->id,
            m_string_get_cstr(path));
        app_rpdl_torrent_open(app, m_string_get_cstr(path));
    } else {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Torrent error",
            "Couldn't save the torrent file:\n");
        m_string_cat(msgbox->message, error);
        app_msgbox_push(app, msgbox);
    }
    m_string_clear(path);
    m_string_clear(error);
}

static void app_rpdl_torrent_downloaded(void* ctx, net_response_t* response) {
    app_rpdl_torrent_t* torrent = ctx;
    app_t* app = torrent->app;
    if(response->error != NET_ERROR_NONE) {
        if(response->error != NET_ERROR_CANCELLED) {
            app_msgbox_push(app, net_response_msgbox(response));
        }
        free(torrent);
        return;
    }
    const void* body = m_bstring_view(response->body, 0, m_bstring_size(response->body));
    const size_t size = m_bstring_size(response->body);
    if(rpdl_is_downtime(body, size)) {
        app_msgbox_push(
            app,
            msgbox_init(
                MSGBOX_LEVEL_WARN,
                "Server downtime",
                "RPDL is currently unreachable,\nplease retry in a few minutes."));
        free(torrent);
        return;
    }
    switch(rpdl_torrent_check(body, size)) {
    case RPDL_CHECK_OK:
        app_rpdl_torrent_write(app, torrent, body, size);
        break;
    case RPDL_CHECK_UNAUTHENTICATED:
        PLAT_LOG_D(PFX, "Token rejected");
        m_string_reset(app->settings->rpdl_token);
        app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_token);
        app_rpdl_torrent_next(app, torrent);
        return;
    case RPDL_CHECK_UNKNOWN:
    case RPDL_CHECK_INVALID:
        app_rpdl_unknown(app, response);
        break;
    }
    free(torrent);
}

static void app_rpdl_torrent_logged_in(app_t* app, void* ctx, bool ok) {
    app_rpdl_torrent_t* torrent = ctx;
    if(!ok) {
        free(torrent);
        return;
    }
    m_string_t url, auth;
    m_string_init_printf(
        url,
        "%s/api/torrent/download/%lld",
        app->rpdl_host,
        (long long)torrent->id);
    m_string_init_printf(auth, "Bearer %s", m_string_get_cstr(app->settings->rpdl_token));
    const net_header_t headers[] = {{"Authorization", m_string_get_cstr(auth)}};
    net_submit(
        app->net,
        &(net_request_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .headers = headers,
            .headers_count = ARRAY_LEN(headers),
            .done = app_rpdl_torrent_downloaded,
            .ctx = torrent,
        });
    m_string_clear(url);
    m_string_clear(auth);
}

// Python's get_torrent_file(), which logs in again once when the token doesn't work
static void app_rpdl_torrent_next(app_t* app, app_rpdl_torrent_t* torrent) {
    if(torrent->tries++ >= 2) {
        free(torrent);
        return;
    }
    app_rpdl_assert_login(app, app_rpdl_torrent_logged_in, torrent);
}

void app_rpdl_torrent(app_t* app, int64_t id, bool save) {
    app_rpdl_torrent_t* torrent = malloc(sizeof(app_rpdl_torrent_t));
    *torrent = (app_rpdl_torrent_t){.app = app, .id = id, .save = save};
    app_rpdl_torrent_next(app, torrent);
}
