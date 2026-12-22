#include "_side_bar.h"

#include "../ui.h"

static void gui_ui_side_bar_style_apply(gui_t* gui) {
    gui_ui_apply_styles(gui);
}

static void gui_ui_side_bar_style_restore(gui_t* gui) {
    static const db_settings_column_t columns[] = {
        DB_SETTINGS_COLUMN_style_corner_radius,
        DB_SETTINGS_COLUMN_style_accent,
        DB_SETTINGS_COLUMN_style_alt_bg,
        DB_SETTINGS_COLUMN_style_bg,
        DB_SETTINGS_COLUMN_style_border,
        DB_SETTINGS_COLUMN_style_text,
        DB_SETTINGS_COLUMN_style_text_dim,
    };
    settings_style_defaults(gui->app->settings);
    gui_ui_apply_styles(gui);
    for(size_t i = 0; i < ARRAY_LEN(columns); i++) {
        app_setting_changed(gui->app, columns[i]);
    }
}

static const side_bar_row_t rows[] = {
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, style_corner_radius),
        .label = "Corner radius:",
        .speed = 0.04f,
        .min = 0,
        .max = 6,
        .format = "%d px",
        .action = gui_ui_side_bar_style_apply,
    },

    SIDE_BAR_GROUP("Colors"),
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_accent), .label = "Accent:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_bg), .label = "Background:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_alt_bg), .label = "Alt background:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_border), .label = "Border:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_text), .label = "Text:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_text_dim), .label = "Text dim:"},
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Defaults:",
        .tooltip = "Restores the corner radius and all colors. A styles.toml file in the data "
                   "folder is also applied at startup, without being saved.",
        .button = "Restore",
        .action = gui_ui_side_bar_style_restore,
    },
};
SIDE_BAR_SECTION(side_bar_style, "Style", rows);
