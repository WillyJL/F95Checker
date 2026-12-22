#pragma once

#include "../_ui.h"

float32_t gui_ui_side_bar_right_width(gui_t* gui);
// Starts a table with labels on the left and controls on the right, false if collapsed
bool gui_ui_side_bar_section(gui_t* gui, const char* name, bool collapsible);
void gui_ui_side_bar_section_end(gui_t* gui);
// Starts a row, the control goes after it. Tooltip can be NULL.
void gui_ui_side_bar_label(gui_t* gui, const char* label, const char* tooltip);
// Row with only text
void gui_ui_side_bar_info(gui_t* gui, const char* text);
void gui_ui_side_bar_browser(gui_t* gui);
void gui_ui_side_bar_extension(gui_t* gui);
void gui_ui_side_bar_images(gui_t* gui);
void gui_ui_side_bar_interface(gui_t* gui);
void gui_ui_side_bar_labels(gui_t* gui);
void gui_ui_side_bar_manage(gui_t* gui);
void gui_ui_side_bar_proxy(gui_t* gui);
void gui_ui_side_bar_refresh_settings(gui_t* gui);
void gui_ui_side_bar_startup(gui_t* gui);
void gui_ui_side_bar_style(gui_t* gui);
void gui_ui_side_bar_tabs(gui_t* gui);

// These save the setting when changed and return true
bool gui_ui_side_bar_checkbox(gui_t* gui, const char* id, bool* value, db_settings_column_t column);
bool gui_ui_side_bar_color(
    gui_t* gui,
    const char* id,
    ImColor4* value,
    db_settings_column_t column);
bool gui_ui_side_bar_drag_int(
    gui_t* gui,
    const char* id,
    int32_t* value,
    db_settings_column_t column,
    float32_t speed,
    int32_t min,
    int32_t max,
    const char* format);
bool gui_ui_side_bar_drag_float(
    gui_t* gui,
    const char* id,
    float32_t* value,
    db_settings_column_t column,
    float32_t speed,
    float32_t min,
    float32_t max,
    const char* format);

#define SIDE_BAR_CHECKBOX(gui, name) \
    gui_ui_side_bar_checkbox(        \
        gui,                         \
        "###" #name,                 \
        &(gui)->app->settings->name, \
        DB_SETTINGS_COLUMN_##name)
#define SIDE_BAR_COLOR(gui, name) \
    gui_ui_side_bar_color(gui, "###" #name, &(gui)->app->settings->name, DB_SETTINGS_COLUMN_##name)
#define SIDE_BAR_DRAG_INT(gui, name, speed, min, max, format) \
    gui_ui_side_bar_drag_int(                                 \
        gui,                                                  \
        "###" #name,                                          \
        &(gui)->app->settings->name,                          \
        DB_SETTINGS_COLUMN_##name,                            \
        speed,                                                \
        min,                                                  \
        max,                                                  \
        format)
#define SIDE_BAR_DRAG_FLOAT(gui, name, speed, min, max, format) \
    gui_ui_side_bar_drag_float(                                 \
        gui,                                                    \
        "###" #name,                                            \
        &(gui)->app->settings->name,                            \
        DB_SETTINGS_COLUMN_##name,                              \
        speed,                                                  \
        min,                                                    \
        max,                                                    \
        format)
