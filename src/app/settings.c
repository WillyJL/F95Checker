#include "_app.h"

#define PFX "App"

net_proxy_t app_net_proxy(proxy_type_t proxy_type) {
    switch(proxy_type) {
    case PROXY_TYPE_SOCKS4:
        return NET_PROXY_SOCKS4;
    case PROXY_TYPE_SOCKS5:
        return NET_PROXY_SOCKS5;
    case PROXY_TYPE_HTTP:
        return NET_PROXY_HTTP;
    case PROXY_TYPE_DISABLED:
        break;
    }
    return NET_PROXY_NONE;
}

void app_net_configure(app_t* app) {
    const settings_t* settings = app->settings;
    const net_config_t config = {
        .proxy = app_net_proxy(settings->proxy_type),
        .proxy_host = m_string_get_cstr(settings->proxy_host),
        .proxy_port = settings->proxy_port,
        .proxy_username = m_string_get_cstr(settings->proxy_username),
        .proxy_password = m_string_get_cstr(settings->proxy_password),
        .timeout = settings->request_timeout,
        .attempts = settings->max_retries + 1,
        .insecure_ssl = settings->insecure_ssl,
    };
    net_configure(app->net, &config);
}

void app_setting_changed(app_t* app, db_settings_column_t column) {
    db_save_setting(app->db, app->settings, column);

    switch(column) {
    case DB_SETTINGS_COLUMN_insecure_ssl:
    case DB_SETTINGS_COLUMN_max_retries:
    case DB_SETTINGS_COLUMN_proxy_type:
    case DB_SETTINGS_COLUMN_proxy_host:
    case DB_SETTINGS_COLUMN_proxy_port:
    case DB_SETTINGS_COLUMN_proxy_username:
    case DB_SETTINGS_COLUMN_proxy_password:
    case DB_SETTINGS_COLUMN_request_timeout:
        app_net_configure(app);
        break;
    case DB_SETTINGS_COLUMN_default_exe_dir:
        app_games_exes_validate(app);
        break;
    case DB_SETTINGS_COLUMN_rpc_enabled:
        app_rpc_update(app);
        break;
    default:
        break;
    }
}

void app_cookies_set(app_t* app, const cookie_dict_t cookies) {
    PLAT_LOG_D(PFX, "Saving %zu cookies", cookie_dict_size(cookies));
    cookie_dict_set(app->cookies, cookies);
    db_save_cookies(app->db, app->cookies);
}

void app_cookies_clear(app_t* app) {
    PLAT_LOG_D(PFX, "Clearing cookies");
    cookie_dict_reset(app->cookies);
    db_save_cookies(app->db, app->cookies);
}
