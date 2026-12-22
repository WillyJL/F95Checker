#include "_side_bar.h"

static void gui_ui_side_bar_proxy_type(gui_t* gui) {
    static const char* names[] = {
        [PROXY_TYPE_DISABLED] = "Disabled",
        [PROXY_TYPE_SOCKS4] = "SOCKS4",
        [PROXY_TYPE_SOCKS5] = "SOCKS5",
        [PROXY_TYPE_HTTP] = "HTTP",
    };
    settings_t* settings = gui->app->settings;
    int32_t current = settings->proxy_type - PROXY_TYPE_DISABLED;
    if(ImGui_ComboChar("###proxy_type", &current, &names[PROXY_TYPE_DISABLED], 4)) {
        settings->proxy_type = (proxy_type_t)(current + PROXY_TYPE_DISABLED);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_proxy_type);
    }
}

static void gui_ui_side_bar_text_setting(
    gui_t* gui,
    const char* id,
    const char* hint,
    m_string_ptr value,
    db_settings_column_t column,
    ImGuiInputTextFlags flags) {
    if(gui_ui_input_text(gui, id, hint, value, flags)) {
        app_setting_changed(gui->app, column);
    }
}

void gui_ui_side_bar_proxy(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Proxy", true)) return;
    settings_t* settings = gui->app->settings;

    gui_ui_side_bar_label(
        gui,
        "Type:",
        "All listed proxy types work with the main F95Checker functionality.\n\n"
        "The integrated browser (also used for login) instead has some limitations due to Qt:\n"
        "- SOCKS4 is not supported at all\n"
        "- SOCKS5 with authentication won't work\n"
        "- HTTP with authentication is not implemented");
    gui_ui_side_bar_proxy_type(gui);

    ImGui_BeginDisabled(settings->proxy_type == PROXY_TYPE_DISABLED);

    gui_ui_side_bar_label(
        gui,
        "Host:",
        "Domain or IP address of proxy server.\n"
        "For example: 127.0.0.1, myproxy.example.com");
    gui_ui_side_bar_text_setting(
        gui,
        "###proxy_host",
        "Domain/IP",
        settings->proxy_host,
        DB_SETTINGS_COLUMN_proxy_host,
        ImGuiInputTextFlags_None);

    gui_ui_side_bar_label(gui, "Port:", NULL);
    SIDE_BAR_DRAG_INT(gui, proxy_port, 0.5f, 1, 65535, NULL);

    gui_ui_side_bar_label(gui, "Username:", "Leave empty if proxy does not require authentication");
    gui_ui_side_bar_text_setting(
        gui,
        "###proxy_username",
        NULL,
        settings->proxy_username,
        DB_SETTINGS_COLUMN_proxy_username,
        ImGuiInputTextFlags_None);

    gui_ui_side_bar_label(gui, "Password:", "Leave empty if proxy does not require authentication");
    gui_ui_side_bar_text_setting(
        gui,
        "###proxy_password",
        NULL,
        settings->proxy_password,
        DB_SETTINGS_COLUMN_proxy_password,
        ImGuiInputTextFlags_Password);

    ImGui_EndDisabled();

    gui_ui_side_bar_section_end(gui);
}
