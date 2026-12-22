#include "_side_bar.h"

void gui_ui_side_bar_startup(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Startup", true)) return;

    gui_ui_side_bar_label(gui, "Refresh at start:", NULL);
    SIDE_BAR_CHECKBOX(gui, start_refresh);

    gui_ui_side_bar_label(
        gui,
        "Start in BG:",
        "F95Checker will start in background mode, hidden in the system tray.");
    SIDE_BAR_CHECKBOX(gui, start_in_background);

    gui_ui_side_bar_label(gui, "Start with system:", NULL);
    // TODO: autostart entry for each os
    ImGui_BeginDisabled(true);
    ImGui_SetCursorPosX(
        ImGui_GetCursorPosX() + gui_ui_side_bar_right_width(gui) - ImGui_GetFrameHeight());
    bool start_with_system = false;
    gui_ui_checkbox(gui, "###start_with_system", &start_with_system);
    ImGui_EndDisabled();

    gui_ui_side_bar_section_end(gui);
}
