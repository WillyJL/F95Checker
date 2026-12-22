#include "_side_bar.h"

void gui_ui_side_bar_refresh_settings(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Refresh", true)) return;
    settings_t* settings = gui->app->settings;

    gui_ui_side_bar_label(gui, "Check alerts and inbox:", NULL);
    SIDE_BAR_CHECKBOX(gui, check_notifs);

    gui_ui_side_bar_label(
        gui,
        "Update notifs banners:",
        "Whether to include a banner image when sending desktop notifications for updates.");
    SIDE_BAR_CHECKBOX(gui, notifs_show_update_banner);

    gui_ui_side_bar_label(gui, "Refresh if archived:", NULL);
    SIDE_BAR_CHECKBOX(gui, refresh_archived_games);

    gui_ui_side_bar_label(gui, "Refresh if completed:", NULL);
    SIDE_BAR_CHECKBOX(gui, refresh_completed_games);

    gui_ui_side_bar_label(
        gui,
        "Connections:",
        "Games are checked 10 at a time for updates, and of those only those with new data are "
        "fetched for all game info from the F95Checker Cache API. This setting determines how many "
        "of those can be fetched simultaneously. In most cases 10 should be fine, but lower it if "
        "your internet struggles when doing a full refresh.");
    SIDE_BAR_DRAG_INT(gui, max_connections, 0.5f, 1, 10, NULL);

    gui_ui_side_bar_label(
        gui,
        "Timeout:",
        "To check for updates, notifications and other functionality, F95Checker sends web "
        "requests (to its dedicated Cache API, to F95zone itself, and to other third-parties like "
        "RPDL.net if you so choose). However this can sometimes go  wrong. The timeout is the "
        "maximum amount of seconds that a request can try to connect for before it fails.\n"
        "A timeout of 10-30 seconds is most typical.");
    SIDE_BAR_DRAG_INT(gui, request_timeout, 0.6f, 1, 120, "%d sec");

    gui_ui_side_bar_label(
        gui,
        "Retries:",
        "While refreshing, a lot of web requests are made quite quickly, so some of them might "
        "fail. This setting determines how many times a failed request will be reattempted before "
        "failing completely. However these connection errors are often caused by misconfigured "
        "connections and timeout values, so try to tinker with those instead of the retries "
        "value. This setting should only be used if you know your connection is very unreliable.\n"
        "Usually 2 max retries are fine for stable connections.");
    SIDE_BAR_DRAG_INT(gui, max_retries, 0.05f, 0, 10, NULL);

    gui_ui_side_bar_label(
        gui,
        "No semaphore timeout:",
        "If you are having connection issues specifically with 'WinError 121' and 'The semaphore "
        "timeout period has expired' then try to enable this option, it will suppress these "
        "errors and retry all connections as if they never happened. However this type of error is "
        "usually caused by hardware or driver issues, or some bad Windows updates. It is "
        "recommended you first try to repair your system with sfc and DISM (Google them) and "
        "update your drivers. Use this option as a last resort.");
    SIDE_BAR_CHECKBOX(gui, ignore_semaphore_timeouts);

    gui_ui_side_bar_label(gui, "Insecure SSL:", NULL);
    SIDE_BAR_CHECKBOX(gui, insecure_ssl);

    // Python shows its count of asyncio tasks here, which has no equivalent

    gui_ui_side_bar_label(
        gui,
        "BG interval:",
        "When F95Checker is in background mode it automatically refreshes your games "
        "periodically. This controls how often (in minutes) this happens.");
    SIDE_BAR_DRAG_INT(gui, bg_refresh_interval, 4.0f, 30, 1440, "%d min");

    ImGui_BeginDisabled(!settings->check_notifs);
    gui_ui_side_bar_label(
        gui,
        "BG notifs intv:",
        "When F95Checker is in background mode it automatically checks your notifications "
        "periodically. This controls how often (in minutes) this happens.");
    SIDE_BAR_DRAG_INT(gui, bg_notifs_interval, 4.0f, 15, 1440, "%d min");
    ImGui_EndDisabled();

    m_string_t text;
    m_string_init(text);
    gui_ui_timestamp_format(gui, settings->last_successful_refresh, text);
    m_string_t label;
    m_string_init_printf(
        label,
        "Last refresh: %s",
        m_string_empty_p(text) ? "Never" : m_string_get_cstr(text));
    gui_ui_side_bar_info(gui, m_string_get_cstr(label));
    m_string_clear(label);
    m_string_clear(text);

    gui_ui_side_bar_section_end(gui);
}
