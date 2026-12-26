#include "_app.h"

#include <json-c/json.h>

#include "downloads/downloads.h"
#include "game/exe.h"

#define PFX "DDL"

// Python's limit on the game folder name
#define APP_DDL_FOLDER_LENGTH 32

struct app_ddl_t {
    app_ddl_state_t state;
    // Bumped by each list, so late responses and logins of older ones are ignored
    uint32_t list;
    game_id_t id;
    m_string_t message;
    f95zone_ddl_section_array_t sections;
    m_string_t session;
    app_f95zone_request_t* request;
};

void app_ddl_init(app_t* app) {
    app_ddl_t* ddl = malloc(sizeof(app_ddl_t));
    *ddl = (app_ddl_t){.state = APP_DDL_NONE};
    m_string_init(ddl->message);
    f95zone_ddl_section_array_init(ddl->sections);
    m_string_init(ddl->session);
    app->ddl = ddl;
}

void app_ddl_free(app_t* app) {
    app_ddl_t* ddl = app->ddl;
    plat_assert(ddl->request == NULL);
    m_string_clear(ddl->message);
    f95zone_ddl_section_array_clear(ddl->sections);
    m_string_clear(ddl->session);
    free(ddl);
}

app_ddl_state_t app_ddl_state(app_t* app) {
    return app->ddl->state;
}

const char* app_ddl_message(app_t* app) {
    return m_string_get_cstr(app->ddl->message);
}

const f95zone_ddl_section_array_t* app_ddl_sections(app_t* app) {
    return &app->ddl->sections;
}

// Classified like Python's raise_f95zone_error() of the body, NULL with the user told why
static json_object* app_ddl_response_json(app_t* app, net_response_t* response) {
    if(response->error != NET_ERROR_NONE) {
        app_msgbox_push(app, net_response_msgbox(response));
        return NULL;
    }
    const f95zone_result_t result = f95zone_classify(response->body);
    if(result != F95ZONE_RESULT_OK) {
        msgbox_t* msgbox = f95zone_result_msgbox(result, response->body);
        if(msgbox != NULL) app_msgbox_push(app, msgbox);
        return NULL;
    }
    m_string_t body;
    m_string_init(body);
    m_string_set_cstrn(
        body,
        (const char*)m_bstring_view(response->body, 0, m_bstring_size(response->body)),
        m_bstring_size(response->body));
    json_object* json = json_tokener_parse(m_string_get_cstr(body));
    m_string_clear(body);
    return json;
}

static void app_ddl_unknown(app_t* app, net_response_t* response) {
    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_ERROR,
        "DDL error",
        "F95zone Donor DDL returned an unknown response.");
    const size_t size = MIN(m_bstring_size(response->body), (size_t)10000);
    m_string_printf(
        msgbox->more,
        "%.*s",
        (int)size,
        (const char*)m_bstring_view(response->body, 0, size));
    app_msgbox_push(app, msgbox);
}

static void app_ddl_fail(app_t* app) {
    // Python leaves the popup loading, here it says it failed
    app->ddl->state = APP_DDL_FAILED;
}

static void app_ddl_submit(app_t* app, bool retry);

static void app_ddl_logged_in(app_t* app, void* ctx, app_f95zone_login_t result) {
    app_ddl_t* ddl = app->ddl;
    if((uint32_t)(uintptr_t)ctx != ddl->list) return;
    if(result == APP_F95ZONE_LOGIN_OK) {
        app_ddl_submit(app, true);
    } else {
        ddl->state = APP_DDL_CLOSED;
    }
}

static void app_ddl_list_done(app_t* app, void* ctx, net_response_t* response) {
    app_ddl_t* ddl = app->ddl;
    const bool retry = (uintptr_t)ctx & 1;
    if((uint32_t)((uintptr_t)ctx >> 1) != ddl->list) return;
    ddl->request = NULL;
    if(response->error == NET_ERROR_CANCELLED) {
        ddl->state = APP_DDL_NONE;
        return;
    }
    json_object* json = app_ddl_response_json(app, response);
    if(json == NULL) {
        app_ddl_fail(app);
        return;
    }
    f95zone_ddl_section_array_reset(ddl->sections);
    const f95zone_ddl_t result = f95zone_ddl_list(json, ddl->sections, ddl->session);
    if(result == F95ZONE_DDL_NOT_LOGGED_IN && !retry) {
        json_object_put(json);
        app_f95zone_assert_login(app, false, app_ddl_logged_in, (void*)(uintptr_t)ddl->list);
        return;
    }
    switch(result) {
    case F95ZONE_DDL_OK:
        PLAT_LOG_D(PFX, "%zu sections", f95zone_ddl_section_array_size(ddl->sections));
        ddl->state = APP_DDL_DONE;
        break;
    case F95ZONE_DDL_NOT_DONOR:
        m_string_set_cstr(ddl->message, "You don't have access to F95zone Donor DDL Service!");
        ddl->state = APP_DDL_MESSAGE;
        break;
    case F95ZONE_DDL_NOT_LOGGED_IN:
    case F95ZONE_DDL_ERROR: {
        const f95zone_result_t json_result = f95zone_classify_json(json);
        app_msgbox_push(app, f95zone_result_json_msgbox(json_result, json));
        app_ddl_fail(app);
        break;
    }
    case F95ZONE_DDL_INVALID:
        f95zone_ddl_section_array_reset(ddl->sections);
        app_ddl_unknown(app, response);
        app_ddl_fail(app);
        break;
    }
    json_object_put(json);
}

static void app_ddl_submit(app_t* app, bool retry) {
    app_ddl_t* ddl = app->ddl;
    m_string_t url, body;
    m_string_init_printf(url, "%s/sam/dddl.php?raw=1", app_f95zone_host(app));
    m_string_init_printf(body, "thread_id=%d", ddl->id);
    ddl->request = app_f95zone_request(
        app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_POST,
            .url = m_string_get_cstr(url),
            .body = m_string_get_cstr(body),
            .body_size = m_string_size(body),
            .done = app_ddl_list_done,
            .ctx = (void*)(((uintptr_t)ddl->list << 1) | retry),
        });
    m_string_clear(url);
    m_string_clear(body);
}

void app_ddl_list(app_t* app, game_id_t id) {
    app_ddl_t* ddl = app->ddl;
    if(ddl->request != NULL) {
        app_f95zone_cancel(app, ddl->request);
        ddl->request = NULL;
    }
    ddl->list++;
    ddl->id = id;
    ddl->state = APP_DDL_LOADING;
    m_string_reset(ddl->message);
    m_string_reset(ddl->session);
    f95zone_ddl_section_array_reset(ddl->sections);
    PLAT_LOG_D(PFX, "Listing files of %d", id);
    app_ddl_submit(app, false);
}

typedef struct {
    app_ddl_link_done_t done;
    void* ctx;
} app_ddl_link_t;

static void app_ddl_link_done(app_t* app, void* ctx, net_response_t* response) {
    app_ddl_link_t* link = ctx;
    m_string_t url;
    m_string_init(url);
    cookie_dict_t cookies;
    cookie_dict_init(cookies);
    bool ok = false;
    json_object* json = NULL;
    if(response->error != NET_ERROR_CANCELLED) {
        json = app_ddl_response_json(app, response);
    }
    if(json != NULL) {
        const f95zone_result_t result = f95zone_classify_json(json);
        if(result != F95ZONE_RESULT_OK) {
            app_msgbox_push(app, f95zone_result_json_msgbox(result, json));
        } else if(!f95zone_ddl_link(json, url, cookies)) {
            app_ddl_unknown(app, response);
        } else {
            ok = true;
        }
        json_object_put(json);
    }
    link->done(app, link->ctx, ok ? m_string_get_cstr(url) : NULL, cookies);
    m_string_clear(url);
    cookie_dict_clear(cookies);
    free(link);
}

void app_ddl_link(app_t* app, const f95zone_ddl_file_t* file, app_ddl_link_done_t done, void* ctx) {
    app_ddl_t* ddl = app->ddl;
    app_ddl_link_t* link = malloc(sizeof(app_ddl_link_t));
    *link = (app_ddl_link_t){.done = done, .ctx = ctx};
    m_string_t url, body;
    m_string_init_printf(url, "%s/sam/dddl.php?raw=1", app_f95zone_host(app));
    m_string_init_printf(body, "thread_id=%d&file=", ddl->id);
    app_f95zone_escape(m_string_get_cstr((*file)->id), body);
    m_string_cat_cstr(body, "&session=");
    app_f95zone_escape(m_string_get_cstr(ddl->session), body);
    app_f95zone_request(
        app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_POST,
            .url = m_string_get_cstr(url),
            .body = m_string_get_cstr(body),
            .body_size = m_string_size(body),
            .done = app_ddl_link_done,
            .ctx = link,
        });
    m_string_clear(url);
    m_string_clear(body);
}

static void app_ddl_opened(app_t* app, void* ctx, const char* url, const cookie_dict_t cookies) {
    UNUSED(ctx);
    UNUSED(cookies);
    if(url != NULL) app_open_webpage(app, url);
}

void app_ddl_open(app_t* app, const f95zone_ddl_file_t* file) {
    app_ddl_link(app, file, app_ddl_opened, NULL);
}

void app_ddl_download_id(game_id_t id, const f95zone_ddl_file_t* file, m_string_ptr out) {
    m_string_printf(out, "%d/%s", id, m_string_get_cstr((*file)->filename));
}

static void app_ddl_download_link(
    app_t* app,
    void* ctx,
    const char* url,
    const cookie_dict_t cookies) {
    m_string_ptr id = ctx;
    app_download_t* download = app_download_find(app, m_string_get_cstr(id));
    m_string_clear(id);
    free(id);
    if(download == NULL || download->state != APP_DOWNLOAD_PREPARING) return;
    if(url == NULL) {
        app_download_remove(app, download);
        return;
    }
    app_download_start(app, download, url, cookies);
}

void app_ddl_download(app_t* app, const game_t* game, const f95zone_ddl_file_t* file) {
    m_string_t name;
    m_string_init(name);
    if(!downloads_file_name(m_string_get_cstr((*file)->filename), name)) {
        app_msgbox_push(
            app,
            msgbox_init(
                MSGBOX_LEVEL_ERROR,
                "Invalid file name",
                "The name of this file can't be saved."));
        m_string_clear(name);
        return;
    }
    // Python's clean_str(game.name)[:32]
    m_string_t folder;
    m_string_init(folder);
    game_exe_clean_str(m_string_get_cstr(game->name), folder);
    if(m_string_size(folder) > APP_DDL_FOLDER_LENGTH) {
        m_string_left(folder, APP_DDL_FOLDER_LENGTH);
    }
    plat_path_t* path = app_downloads_dir(app);
    // Python would use the downloads folder itself, and remove it when left empty
    const int32_t nest_level = m_string_empty_p(folder) ? 0 : 1;
    if(nest_level > 0) plat_path_join(path, m_string_get_cstr(folder));
    plat_path_join(path, m_string_get_cstr(name));
    m_string_ptr id = malloc(sizeof(m_string_t));
    m_string_init(id);
    app_ddl_download_id(game->id, file, id);
    app_download_t* download = app_download_add(
        app,
        m_string_get_cstr(id),
        m_string_get_cstr(name),
        path,
        nest_level,
        m_string_get_cstr((*file)->sha1));
    if(download != NULL) {
        app_ddl_link(app, file, app_ddl_download_link, id);
    } else {
        m_string_clear(id);
        free(id);
    }
    plat_path_free(path);
    m_string_clear(folder);
    m_string_clear(name);
}
