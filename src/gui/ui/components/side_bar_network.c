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

static bool gui_ui_side_bar_no_proxy(gui_t* gui) {
    return gui->app->settings->proxy_type == PROXY_TYPE_DISABLED;
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Connection"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, max_connections),
        .label = "Connections:",
        .tooltip = "Games are checked 10 at a time for updates, and of those only those with new "
                   "data are fetched for all game info from the F95Checker Cache API. This setting "
                   "determines how many of those can be fetched simultaneously. In most cases 10 "
                   "should be fine, but lower it if your internet struggles when doing a full "
                   "refresh.",
        .speed = 0.5f,
        .min = 1,
        .max = 10,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, request_timeout),
        .label = "Timeout:",
        .tooltip = "To check for updates, notifications and other functionality, F95Checker sends "
                   "web requests (to its dedicated Cache API, to F95zone itself, and to other "
                   "third-parties like RPDL.net if you so choose). However this can sometimes go  "
                   "wrong. The timeout is the maximum amount of seconds that a request can try to "
                   "connect for before it fails.\n"
                   "A timeout of 10-30 seconds is most typical.",
        .speed = 0.6f,
        .min = 1,
        .max = 120,
        .format = "%d sec",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, max_retries),
        .label = "Retries:",
        .tooltip = "While refreshing, a lot of web requests are made quite quickly, so some of "
                   "them might fail. This setting determines how many times a failed request will "
                   "be reattempted before failing completely. However these connection errors are "
                   "often caused by misconfigured connections and timeout values, so try to tinker "
                   "with those instead of the retries value. This setting should only be used if "
                   "you know your connection is very unreliable.\n"
                   "Usually 2 max retries are fine for stable connections.",
        .speed = 0.05f,
        .min = 0,
        .max = 10,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, ignore_semaphore_timeouts),
        .label = "No semaphore timeout:",
        .tooltip = "If you are having connection issues specifically with 'WinError 121' and 'The "
                   "semaphore timeout period has expired' then try to enable this option, it will "
                   "suppress these errors and retry all connections as if they never happened. "
                   "However this type of error is usually caused by hardware or driver issues, or "
                   "some bad Windows updates. It is recommended you first try to repair your "
                   "system with sfc and DISM (Google them) and update your drivers. Use this option "
                   "as a last resort.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, insecure_ssl),
        .label = "Insecure SSL:",
    },
    // Python shows its count of asyncio tasks here, which has no equivalent

    SIDE_BAR_GROUP("Proxy"),
    {
        .type = SIDE_BAR_ROW_CUSTOM,
        .label = "Type:",
        .tooltip = "All listed proxy types work with the main F95Checker functionality.\n\n"
                   "The integrated browser (also used for login) instead has some limitations due "
                   "to Qt:\n"
                   "- SOCKS4 is not supported at all\n"
                   "- SOCKS5 with authentication won't work\n"
                   "- HTTP with authentication is not implemented",
        .draw = gui_ui_side_bar_proxy_type,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_TEXT, proxy_host),
        .label = "Host:",
        .tooltip = "Domain or IP address of proxy server.\n"
                   "For example: 127.0.0.1, myproxy.example.com",
        .hint = "Domain/IP",
        .disabled = gui_ui_side_bar_no_proxy,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, proxy_port),
        .label = "Port:",
        .speed = 0.5f,
        .min = 1,
        .max = 65535,
        .disabled = gui_ui_side_bar_no_proxy,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_TEXT, proxy_username),
        .label = "Username:",
        .tooltip = "Leave empty if proxy does not require authentication",
        .disabled = gui_ui_side_bar_no_proxy,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_TEXT, proxy_password),
        .label = "Password:",
        .tooltip = "Leave empty if proxy does not require authentication",
        .flags = ImGuiInputTextFlags_Password,
        .disabled = gui_ui_side_bar_no_proxy,
    },
};
SIDE_BAR_SECTION(side_bar_network, "Network", rows);
