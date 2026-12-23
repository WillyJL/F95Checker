#include "_side_bar.h"

static void gui_ui_side_bar_start_with_system(gui_t* gui) {
    ImGui_SetCursorPosX(
        ImGui_GetCursorPosX() + gui_ui_side_bar_right_width(gui) - ImGui_GetFrameHeight());
    bool start_with_system = gui->app->start_with_system;
    if(gui_ui_checkbox(gui, "###start_with_system", &start_with_system)) {
        app_start_with_system(gui->app, start_with_system);
    }
}

static bool gui_ui_side_bar_no_autostart(gui_t* gui) {
    UNUSED(gui);
    return !app_autostart_supported();
}

static bool gui_ui_side_bar_no_notifs(gui_t* gui) {
    return !gui->app->settings->check_notifs;
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Startup"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, start_refresh),
        .label = "Refresh at start:",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, start_in_background),
        .label = "Start in background:",
        .tooltip = "F95Checker will start in background mode, hidden in the system tray.",
    },
    {
        .type = SIDE_BAR_ROW_CUSTOM,
        .label = "Start with system:",
        .draw = gui_ui_side_bar_start_with_system,
        .disabled = gui_ui_side_bar_no_autostart,
    },

    SIDE_BAR_GROUP("Background mode"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, background_on_close),
        .label = "Background on close:",
        .tooltip = "When closing the window F95Checker will instead switch to background mode. "
                   "Quit the app via the tray icon.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, bg_refresh_interval),
        .label = "Refresh every:",
        .tooltip = "When F95Checker is in background mode it automatically refreshes your games "
                   "periodically. This controls how often (in minutes) this happens.",
        .speed = 4.0f,
        .min = 30,
        .max = 1440,
        .format = "%d min",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, bg_notifs_interval),
        .label = "Notifs every:",
        .tooltip = "When F95Checker is in background mode it automatically checks your "
                   "notifications periodically. This controls how often (in minutes) this "
                   "happens.",
        .speed = 4.0f,
        .min = 15,
        .max = 1440,
        .format = "%d min",
        .disabled = gui_ui_side_bar_no_notifs,
    },
};
SIDE_BAR_SECTION(side_bar_background, "Background", rows);
