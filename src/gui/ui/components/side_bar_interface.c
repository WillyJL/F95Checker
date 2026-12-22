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

// Format input with a preview of the current time below it
static void gui_ui_side_bar_time_format(
    gui_t* gui,
    const char* id,
    const char* context_id,
    m_string_ptr format,
    db_settings_column_t column,
    const char* preview_label) {
    if(gui_ui_input_text(gui, id, NULL, format, ImGuiInputTextFlags_None)) {
        app_setting_changed(gui->app, column);
    }
    if(ImGui_BeginPopupContextItemEx(context_id, ImGuiPopupFlags_MouseButtonRight)) {
        if(gui_ui_text_context(gui, format, true)) {
            app_setting_changed(gui->app, column);
        }
        ImGui_EndPopup();
    }

    m_string_t text;
    m_string_init(text);
    gui_ui_time_format(m_string_get_cstr(format), time(NULL), text);
    m_string_t label;
    m_string_init_printf(label, "%s: %s", preview_label, m_string_get_cstr(text));
    gui_ui_side_bar_info(gui, m_string_get_cstr(label));
    m_string_clear(label);
    m_string_clear(text);
}

void gui_ui_side_bar_interface(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Interface", true)) return;
    settings_t* settings = gui->app->settings;

    gui_ui_side_bar_label(gui, "Scaling:", NULL);
    gui_ui_side_bar_scaling(gui);

    gui_ui_side_bar_label(
        gui,
        "BG on close:",
        "When closing the window F95Checker will instead switch to background mode. Quit the app "
        "via the tray icon.");
    SIDE_BAR_CHECKBOX(gui, background_on_close);

    gui_ui_side_bar_label(
        gui,
        "Table header ouside list:",
        "Shows the table header in all view modes, allowing to change sorting and shown elements "
        "ouside of list mode.");
    SIDE_BAR_CHECKBOX(gui, table_header_outside_list);

    gui_ui_side_bar_label(
        gui,
        "Grid columns:",
        "How many games will show in each row in grid view. It is a maximum value because when "
        "there is insufficient space to show all these columns, the number will be internally "
        "reduced to render each grid cell properly.");
    SIDE_BAR_DRAG_INT(gui, grid_columns, 0.05f, 1, 10, NULL);

    gui_ui_side_bar_label(gui, "Smooth scrolling:", NULL);
    SIDE_BAR_CHECKBOX(gui, scroll_smooth);

    ImGui_BeginDisabled(!settings->scroll_smooth);
    gui_ui_side_bar_label(
        gui,
        "Smoothness:",
        "How fast or slow the smooth scrolling animation is. Default is 8.");
    SIDE_BAR_DRAG_FLOAT(gui, scroll_smooth_speed, 0.25f, 0.1f, 50.0f, NULL);
    ImGui_EndDisabled();

    gui_ui_side_bar_label(
        gui,
        "Scroll mult:",
        "Multiplier for how much a single scroll event should actually scroll. Default is 1.");
    SIDE_BAR_DRAG_FLOAT(gui, scroll_amount, 0.05f, 0.1f, 10.0f, "%.2fx");

    gui_ui_side_bar_label(
        gui,
        "Quick filters:",
        "When this is enabled you can click on some widgets to quickly add filters for them. This "
        "includes: type, tag and label widgets, and status and update icons.");
    SIDE_BAR_CHECKBOX(gui, quick_filters);

    gui_ui_side_bar_label(gui, "Compact timeline:", NULL);
    SIDE_BAR_CHECKBOX(gui, compact_timeline);

    gui_ui_side_bar_label(gui, "Highlight tags:", NULL);
    SIDE_BAR_CHECKBOX(gui, highlight_tags);

    gui_ui_side_bar_label(gui, "Tags to highlight:", NULL);
    // TODO: tag highlights popup
    ImGui_BeginDisabled(true);
    ImGui_ButtonEx("Select", (ImVec2){gui_ui_side_bar_right_width(gui), 0.0f});
    ImGui_EndDisabled();

    gui_ui_side_bar_label(
        gui,
        "Time format:",
        "The format expression to use for full timestamps. Uses the strftime specification. "
        "Default is '%d/%m/%Y %H:%M'.");
    gui_ui_side_bar_time_format(
        gui,
        "###timestamp_format",
        "###timestamp_format_context",
        settings->timestamp_format,
        DB_SETTINGS_COLUMN_timestamp_format,
        "Time");

    gui_ui_side_bar_label(
        gui,
        "Date format:",
        "The format expression to use for short datestamps. Uses the strftime specification. "
        "Default is '%b %d, %Y'.");
    gui_ui_side_bar_time_format(
        gui,
        "###datestamp_format",
        "###datestamp_format_context",
        settings->datestamp_format,
        DB_SETTINGS_COLUMN_datestamp_format,
        "Date");

    // Python had a ratio of monitor frames per app frame, SDL GPU only does on or off
    gui_ui_side_bar_label(
        gui,
        "Vsync:",
        "Vsync means that the framerate should be synced to the one your monitor uses. When off "
        "the framerate is uncapped.");
    if(SIDE_BAR_CHECKBOX(gui, vsync)) {
        gui_window_set_vsync(gui, settings->vsync);
    }

    char framerate[64];
    snprintf(framerate, sizeof(framerate), "Current framerate: %.3f", (double)gui->io->Framerate);
    gui_ui_side_bar_info(gui, framerate);

    gui_ui_side_bar_section_end(gui);
}
