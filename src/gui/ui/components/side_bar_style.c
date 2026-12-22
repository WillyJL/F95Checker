#include "_side_bar.h"

#include "../ui.h"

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

void gui_ui_side_bar_style(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Style", true)) return;

    gui_ui_side_bar_label(gui, "Corner radius:", NULL);
    if(SIDE_BAR_DRAG_INT(gui, style_corner_radius, 0.04f, 0, 6, "%d px")) {
        gui_ui_apply_styles(gui);
    }

    gui_ui_side_bar_label(gui, "Accent:", NULL);
    SIDE_BAR_COLOR(gui, style_accent);

    gui_ui_side_bar_label(gui, "Background:", NULL);
    SIDE_BAR_COLOR(gui, style_bg);

    gui_ui_side_bar_label(gui, "Alt background:", NULL);
    SIDE_BAR_COLOR(gui, style_alt_bg);

    gui_ui_side_bar_label(gui, "Border:", NULL);
    SIDE_BAR_COLOR(gui, style_border);

    gui_ui_side_bar_label(gui, "Text:", NULL);
    SIDE_BAR_COLOR(gui, style_text);

    gui_ui_side_bar_label(gui, "Text dim:", NULL);
    SIDE_BAR_COLOR(gui, style_text_dim);

    gui_ui_side_bar_label(gui, "Defaults:", NULL);
    if(ImGui_ButtonEx("Restore", (ImVec2){gui_ui_side_bar_right_width(gui), 0.0f})) {
        gui_ui_side_bar_style_restore(gui);
    }

    gui_ui_side_bar_section_end(gui);
}
