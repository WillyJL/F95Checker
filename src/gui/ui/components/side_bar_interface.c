#include "_side_bar.h"

#include "../ui.h"
#include "gui/window.h"

static void gui_ui_side_bar_scaling(gui_t* gui) {
    settings_t* settings = gui->app->settings;
    // Only changes when typing a value and accepting it, dragging would rescale while dragging
    float32_t value = settings->interface_scaling;
    ImGui_DragFloatEx("###interface_scaling", &value, FLT_MIN, 0.5f, 4.0f, "%.2fx", 0);
    if(ImGui_IsItemDeactivatedAfterEdit()) {
        settings->interface_scaling = CLAMP(value, 0.5f, 4.0f);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_interface_scaling);
        gui_ui_apply_styles(gui);
    }
}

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

static void gui_ui_side_bar_style_restore_button(gui_t* gui) {
    if(ImGui_ButtonEx(mdi_restore " Restore default theme", (ImVec2){-FLT_MIN, 0.0f})) {
        gui_ui_side_bar_style_restore(gui);
    }
    gui_ui_hover_text(
        gui,
        "Restores the corner radius and all colors. A styles.toml file in the data folder is also "
        "applied at startup, without being saved.",
        NULL,
        false);
}

static bool gui_ui_side_bar_no_smooth_scroll(gui_t* gui) {
    return !gui->app->settings->scroll_smooth;
}

static void gui_ui_side_bar_time_preview(gui_t* gui, m_string_ptr out) {
    gui_ui_time_format(m_string_get_cstr(gui->app->settings->timestamp_format), time(NULL), out);
}

static void gui_ui_side_bar_date_preview(gui_t* gui, m_string_ptr out) {
    gui_ui_time_format(m_string_get_cstr(gui->app->settings->datestamp_format), time(NULL), out);
}

static void gui_ui_side_bar_vsync(gui_t* gui) {
    gui_window_set_vsync(gui, gui->app->settings->vsync);
}

static void gui_ui_side_bar_framerate(gui_t* gui, m_string_ptr out) {
    m_string_printf(out, "%.3f", (double)gui->io->Framerate);
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Size and scrolling"),
    {
        .type = SIDE_BAR_ROW_CUSTOM,
        .label = "Scaling:",
        .tooltip = "Size of the whole interface. Type a value to change it.",
        .draw = gui_ui_side_bar_scaling,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, scroll_smooth),
        .label = "Smooth scrolling:",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_FLOAT, scroll_smooth_speed),
        .label = "Smoothness:",
        .tooltip = "How fast or slow the smooth scrolling animation is. Default is 8.",
        .speed = 0.25f,
        .min = 0.1f,
        .max = 50.0f,
        .disabled = gui_ui_side_bar_no_smooth_scroll,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_FLOAT, scroll_amount),
        .label = "Scroll speed:",
        .tooltip = "Multiplier for how much a single scroll event should actually scroll. Default "
                   "is 1.",
        .speed = 0.05f,
        .min = 0.1f,
        .max = 10.0f,
        .format = "%.2fx",
    },

    SIDE_BAR_GROUP("Theme"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, style_corner_radius),
        .label = "Corner radius:",
        .speed = 0.04f,
        .min = 0,
        .max = 6,
        .format = "%d px",
        .action = gui_ui_side_bar_style_apply,
    },
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_accent), .label = "Accent:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_bg), .label = "Background:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_alt_bg), .label = "Alt background:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_border), .label = "Border:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_text), .label = "Text:"},
    {SIDE_BAR_SETTING(SIDE_BAR_ROW_COLOR, style_text_dim), .label = "Text dim:"},
    {
        .type = SIDE_BAR_ROW_WIDE,
        .label = "Restore default theme",
        .draw = gui_ui_side_bar_style_restore_button,
    },

    SIDE_BAR_GROUP("Views"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, grid_columns),
        .label = "Grid columns:",
        .tooltip = "How many games will show in each row in grid view. It is a maximum value "
                   "because when there is insufficient space to show all these columns, the number "
                   "will be internally reduced to render each grid cell properly.",
        .speed = 0.05f,
        .min = 1,
        .max = 10,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, table_header_outside_list),
        .label = "Header in all views:",
        .tooltip = "Shows the table header in all view modes, allowing to change sorting and shown "
                   "elements ouside of list mode.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, quick_filters),
        .label = "Quick filters:",
        .tooltip = "When this is enabled you can click on some widgets to quickly add filters for "
                   "them. This includes: type, tag and label widgets, and status and update icons.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, compact_timeline),
        .label = "Compact timeline:",
    },

    SIDE_BAR_GROUP("Tags"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, highlight_tags),
        .label = "Highlight tags:",
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Tags to highlight:",
        .button = "Select",
        .action = gui_ui_tag_highlights_open,
    },

    SIDE_BAR_GROUP("Dates"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_TEXT, timestamp_format),
        .icons = true,
        .label = "Time format:",
        .tooltip = "The format expression to use for full timestamps. Uses the strftime "
                   "specification. Default is '%d/%m/%Y %H:%M'.",
    },
    {
        .type = SIDE_BAR_ROW_INFO,
        .label = "Time:",
        .info = gui_ui_side_bar_time_preview,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_TEXT, datestamp_format),
        .icons = true,
        .label = "Date format:",
        .tooltip = "The format expression to use for short datestamps. Uses the strftime "
                   "specification. Default is '%b %d, %Y'.",
    },
    {
        .type = SIDE_BAR_ROW_INFO,
        .label = "Date:",
        .info = gui_ui_side_bar_date_preview,
    },

    SIDE_BAR_GROUP("Rendering"),
    // Python had a ratio of monitor frames per app frame, SDL GPU only does on or off
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, vsync),
        .label = "Vsync:",
        .tooltip = "Vsync means that the framerate should be synced to the one your monitor uses. "
                   "When off the framerate is uncapped.",
        .action = gui_ui_side_bar_vsync,
    },
    {
        .type = SIDE_BAR_ROW_INFO,
        .label = "Framerate:",
        .info = gui_ui_side_bar_framerate,
    },
};
SIDE_BAR_SECTION(side_bar_interface, "Interface", rows);
