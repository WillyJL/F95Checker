#include "_app.h"

#include <errno.h>
#include <string.h>

#define PFX "App"

// In its own dir with the Qt it ships with
#define APP_WEBVIEW_DIR_NAME "webview"
#define APP_WEBVIEW_EXE_NAME "F95Checker-webview"

struct app_webview_t {
    app_t* app;
    webview_t* webview;
    webview_callback_t callback;
    void* ctx;
};

void app_webviews_init(app_t* app) {
    app->window_x = 0;
    app->window_y = 0;
    app->window_width = 0;
    app->window_height = 0;
    app->webview_exe = NULL;
    app_webview_array_init(app->webviews);
}

plat_path_t* app_webview_exe(app_t* app) {
    if(app->webview_exe != NULL) return plat_path_init(app->webview_exe);
    plat_path_t* exe = plat_path_init_self();
    if(exe != NULL) {
        plat_path_parent(exe);
        plat_path_join(exe, APP_WEBVIEW_DIR_NAME);
        plat_path_join(exe, APP_WEBVIEW_EXE_NAME);
    }
    return exe;
}

void app_webviews_free(app_t* app) {
    for each(app_webview_t**, item, app_webview_array_t, app->webviews) {
        webview_free((*item)->webview);
        free(*item);
    }
    app_webview_array_clear(app->webviews);
}

static void app_webview_callback(void* ctx, webview_t* webview, const webview_event_t* event) {
    app_webview_t* item = ctx;
    if(item->callback != NULL) item->callback(item->ctx, webview, event);
    if(event->type != WEBVIEW_EVENT_CLOSED) return;
    if(event->exited && event->code != 0) {
        PLAT_LOG_W(PFX, "Integrated browser exited with code %d", event->code);
    }
    app_webview_array_t* webviews = &item->app->webviews;
    for(size_t i = 0; i < app_webview_array_size(*webviews); i++) {
        if(*app_webview_array_get(*webviews, i) == item) {
            app_webview_array_erase(*webviews, i);
            break;
        }
    }
    free(item);
}

void app_webview_close(app_t* app, webview_t* webview) {
    for(size_t i = 0; i < app_webview_array_size(app->webviews); i++) {
        app_webview_t* item = *app_webview_array_get(app->webviews, i);
        if(item->webview != webview) continue;
        webview_free(webview);
        app_webview_array_erase(app->webviews, i);
        free(item);
        return;
    }
}

// Truncated and lowercase like Python's rgba_0_1_to_hex(), without the alpha like create_kwargs()
static void app_webview_color(ImColor4 color, char out[8]) {
    snprintf(
        out,
        8,
        "#%.2x%.2x%.2x",
        (uint32_t)(color.x * 255.0f),
        (uint32_t)(color.y * 255.0f),
        (uint32_t)(color.z * 255.0f));
}

webview_t* app_webview_start(
    app_t* app,
    webview_params_t* params,
    bool f95zone_cookies,
    webview_callback_t callback,
    void* ctx,
    m_string_ptr error) {
    const settings_t* settings = app->settings;
    char bg[8];
    char accent[8];
    char text[8];
    char text_dim[8];
    app_webview_color(settings->style_bg, bg);
    app_webview_color(settings->style_accent, accent);
    app_webview_color(settings->style_text, text);
    app_webview_color(settings->style_text_dim, text_dim);
    params->style_bg = bg;
    params->style_accent = accent;
    params->style_text = text;
    params->style_text_dim = text_dim;
    params->style_corner_radius = settings->style_corner_radius;
    params->debug = plat_log_get_level() >= PLAT_LOG_LEVEL_DEBUG;
    params->software = settings->software_webview;
    params->proxy = app_net_proxy(settings->proxy_type);
    params->proxy_host = m_string_get_cstr(settings->proxy_host);
    params->proxy_port = settings->proxy_port;
    params->proxy_username = m_string_get_cstr(settings->proxy_username);
    params->proxy_password = m_string_get_cstr(settings->proxy_password);
    m_string_t rpc_url;
    m_string_init_printf(rpc_url, "http://127.0.0.1:%u", app->rpc_port);
    params->rpc_url = m_string_get_cstr(rpc_url);
    if(params->width > 0 && params->height > 0 && app->window_width > 0 &&
       app->window_height > 0) {
        params->has_pos = true;
        params->x = app->window_x + app->window_width / 2 - params->width / 2;
        params->y = app->window_y + app->window_height / 2 - params->height / 2;
    }

    const size_t cookies_count = f95zone_cookies ? cookie_dict_size(app->cookies) : 0;
    webview_cookie_t* cookies = calloc(MAX(cookies_count, 1), sizeof(webview_cookie_t));
    if(cookies_count > 0) {
        size_t i = 0;
        for each(const cookie_dict_itref_t*, pair, cookie_dict_t, app->cookies) {
            cookies[i++] = (webview_cookie_t){
                .name = m_string_get_cstr(pair->key),
                .value = m_string_get_cstr(pair->value),
            };
        }
        params->cookies_url = app->f95zone_host;
        params->cookies = cookies;
        params->cookies_count = cookies_count;
    }

    plat_path_t* exe = app_webview_exe(app);
    app_webview_t* item = malloc(sizeof(app_webview_t));
    *item = (app_webview_t){.app = app, .callback = callback, .ctx = ctx};
    if(exe != NULL) {
        item->webview = webview_start(plat_path_cstr(exe), params, app_webview_callback, item);
        if(item->webview == NULL) {
            m_string_printf(error, "%s: %s", plat_path_cstr(exe), strerror(errno));
        }
    } else {
        m_string_set_cstr(error, "The path of F95Checker itself is unknown");
    }
    plat_path_free(exe);
    free(cookies);
    m_string_clear(rpc_url);
    params->cookies = NULL;
    params->rpc_url = NULL;
    params->style_bg = NULL;
    params->style_accent = NULL;
    params->style_text = NULL;
    params->style_text_dim = NULL;

    if(item->webview == NULL) {
        free(item);
        return NULL;
    }
    app_webview_array_push_back(app->webviews, item);
    return item->webview;
}
