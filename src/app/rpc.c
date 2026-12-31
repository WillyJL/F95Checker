#include "_app.h"

#include <fonts/fonts.h>
#include <fonts/mdi.h>

#define PFX "Rpc"

static json_object* app_rpc_games(app_t* app) {
    json_object* games = json_object_new_array();
    const char* first_tab_icon = app->settings->default_tab_is_new ? mdi_alert_decagram :
                                                                     mdi_heart_box;
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        const game_t* game = pair->value;
        json_object* item = json_object_new_object();
        json_object_object_add(item, "id", json_object_new_int(game->id));
        json_object_object_add(
            item,
            "icon",
            json_object_new_string(
                game->tab != NULL ? m_string_get_cstr(game->tab->icon) : first_tab_icon));
        char color[10] = "#FD5555";
        if(game->tab != NULL && game->tab->color.w != 0.0f) {
            // Truncated and lowercase like Python's rgba_0_1_to_hex()
            const ImColor4 c = game->tab->color;
            snprintf(
                color,
                sizeof(color),
                "#%.2x%.2x%.2x%.2x",
                (uint32_t)(c.x * 255.0f),
                (uint32_t)(c.y * 255.0f),
                (uint32_t)(c.z * 255.0f),
                (uint32_t)(c.w * 255.0f));
        }
        json_object_object_add(item, "color", json_object_new_string(color));
        json_object_object_add(
            item,
            "notes",
            json_object_new_string(m_string_get_cstr(game->notes)));
        json_object_array_add(games, item);
    }
    return games;
}

static json_object* app_rpc_settings(app_t* app) {
    json_object* settings = json_object_new_object();
    json_object_object_add(
        settings,
        "icon_glow",
        json_object_new_boolean(app->settings->ext_icon_glow));
    json_object_object_add(
        settings,
        "highlight_tags",
        json_object_new_boolean(app->settings->ext_highlight_tags));
    json_object* highlights = json_object_new_object();
    for(game_tag_t tag = 0; tag < _GAME_TAG_MAX; tag++) {
        const tag_highlight_t highlight = app->settings->tags_highlights[tag];
        if(highlight == TAG_HIGHLIGHT_NONE || game_tag[tag].name == NULL) continue;
        json_object_object_add(highlights, game_tag[tag].name, json_object_new_int(highlight));
    }
    json_object_object_add(settings, "tags_highlights", highlights);
    return settings;
}

// Escapes everything past ASCII like Python's json.dumps(), the integrated browser's script reads
// the body as bytes (atob()), so raw UTF-8 would come out as one symbol per byte
static void app_rpc_send_json(rpc_request_t* request, json_object* json) {
    m_string_t text;
    m_string_init_set_cstr(text, json_object_to_json_string_ext(json, JSON_C_TO_STRING_PLAIN));
    json_object_put(json);
    m_string_t ascii;
    m_string_init(ascii);
    m_string_it_t it;
    for(m_string_it(it, text); !m_string_end_p(it); m_string_next(it)) {
        m_string_unicode_t u = m_string_get_cref(it);
        if(u < 0x80) {
            m_string_push_back(ascii, (char)u);
            continue;
        }
        if(u == M_STRING_UNICODE_ERROR || u > 0x10FFFF) u = 0xFFFD;
        if(u > 0xFFFF) {
            u -= 0x10000;
            m_string_cat_printf(ascii, "\\u%04x\\u%04x", 0xD800 + (u >> 10), 0xDC00 + (u & 0x3FF));
        } else {
            m_string_cat_printf(ascii, "\\u%04x", u);
        }
    }
    request->content_type = "application/json";
    m_bstring_push_back_bytes(request->response, m_string_size(ascii), m_string_get_cstr(ascii));
    m_string_clear(ascii);
    m_string_clear(text);
}

// The URLs of the threads to add, false if the body isn't a list of strings
static bool app_rpc_games_add(app_t* app, const rpc_request_t* request) {
    m_string_t text;
    m_string_init(text);
    m_string_set_cstrn(text, request->body, request->body_size);
    json_object* urls = json_tokener_parse(m_string_get_cstr(text));
    bool ok = json_object_is_type(urls, json_type_array);
    m_string_reset(text);
    for(size_t i = 0; ok && i < json_object_array_length(urls); i++) {
        json_object* url = json_object_array_get_idx(urls, i);
        ok = json_object_is_type(url, json_type_string);
        if(ok) m_string_cat_printf(text, "%s\n", json_object_get_string(url));
    }
    json_object_put(urls);

    f95zone_thread_match_array_t threads;
    f95zone_thread_match_array_init(threads);
    if(ok) f95zone_extract_thread_matches(m_string_get_cstr(text), threads);
    if(!f95zone_thread_match_array_empty_p(threads)) {
        if(!app->settings->ext_background_add) {
            app_window_request_list_push_back(app->window_requests, APP_WINDOW_SHOW);
        }
        app_import_t* queued = app_import_list_push_back_new(app->imports);
        f95zone_thread_match_array_swap((*queued)->threads, threads);
        (*queued)->force_summary = false;
    }
    f95zone_thread_match_array_clear(threads);
    m_string_clear(text);
    return ok;
}

static void app_rpc_handle(void* ctx, rpc_request_t* request) {
    app_t* app = ctx;
    const char* path = request->path;
    if(request->method == RPC_METHOD_GET) {
        if(strcmp(path, "/games") == 0) {
            app_rpc_send_json(request, app_rpc_games(app));
        } else if(strcmp(path, "/settings") == 0) {
            app_rpc_send_json(request, app_rpc_settings(app));
        } else if(strcmp(path, "/assets/mdi-webfont.ttf") == 0) {
            request->content_type = "font/ttf";
            request->cache_control = "public, max-age=3600";
            request->static_response = font_materialdesignicons_webfont_data;
            request->static_response_size = font_materialdesignicons_webfont_size;
        } else {
            request->status = 404;
        }
        return;
    }

    if(strcmp(path, "/window/show") == 0) {
        app_window_request_list_push_back(app->window_requests, APP_WINDOW_SHOW);
    } else if(strcmp(path, "/window/hide") == 0) {
        app_window_request_list_push_back(app->window_requests, APP_WINDOW_HIDE);
    } else if(strcmp(path, "/window/refresh_styles") == 0) {
        app_window_request_list_push_back(app->window_requests, APP_WINDOW_REFRESH_STYLES);
    } else if(strcmp(path, "/games/add") == 0) {
        // Python fails on anything but a list of strings
        if(!app_rpc_games_add(app, request)) request->status = 500;
    } else {
        request->status = 404;
    }
}

void app_rpc_update(app_t* app) {
    if(app->settings->rpc_enabled == (app->rpc != NULL)) return;
    if(app->rpc != NULL) {
        rpc_free(app->rpc);
        app->rpc = NULL;
        return;
    }
    m_string_t error;
    m_string_init(error);
    app->rpc = rpc_init(app->rpc_port, app_rpc_handle, app, error);
    if(app->rpc == NULL) {
        // Python misses the newline after the first cause
        m_string_t message;
        m_string_init_printf(
            message,
            "Failed to start RPC server on localhost port %u:\n%s\n"
            "\n"
            "This means that the web browser extension will not work, while F95Checker\n"
            "itself should be unaffected. Some common causes are:\n"
            " - Antivirus or firewall\n"
            " - Docker\n"
            " - Hyper-V\n",
            app->rpc_port,
            m_string_get_cstr(error));
        app_msgbox_push(
            app,
            msgbox_init(MSGBOX_LEVEL_WARN, "RPC server error", m_string_get_cstr(message)));
        m_string_clear(message);
    }
    m_string_clear(error);
}
