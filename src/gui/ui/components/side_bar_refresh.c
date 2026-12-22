#include "_side_bar.h"

static void gui_ui_side_bar_last_refresh(gui_t* gui, m_string_ptr out) {
    gui_ui_timestamp_format(gui, gui->app->settings->last_successful_refresh, out);
    if(m_string_empty_p(out)) {
        m_string_set(out, "Never");
    }
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Games"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, refresh_archived_games),
        .label = "Refresh if archived:",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, refresh_completed_games),
        .label = "Refresh if completed:",
    },
    {
        .type = SIDE_BAR_ROW_INFO,
        .label = "Last refresh:",
        .info = gui_ui_side_bar_last_refresh,
    },

    SIDE_BAR_GROUP("Notifications"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, check_notifs),
        .label = "Check alerts and inbox:",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, notifs_show_update_banner),
        .label = "Update banners:",
        .tooltip = "Whether to include a banner image when sending desktop notifications for "
                   "updates.",
    },

    SIDE_BAR_GROUP("App updates"),
    // TODO: check for updates again when changed
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, app_beta_updates),
        .label = "Beta versions:",
        .tooltip = "Whether F95Checker will update to beta versions instead of stable ones.",
    },
};
SIDE_BAR_SECTION(side_bar_refresh, "Refresh", rows);
