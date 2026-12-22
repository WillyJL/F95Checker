#include "_side_bar.h"

void gui_ui_side_bar_tabs(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Tabs", true)) return;

    gui_ui_side_bar_label(gui, "Filter all tabs:", NULL);
    if(SIDE_BAR_CHECKBOX(gui, filter_all_tabs)) {
        gui->ui_state.need_game_index_rebuild = true;
    }

    gui_ui_side_bar_label(gui, "Hide empty tabs:", NULL);
    SIDE_BAR_CHECKBOX(gui, hide_empty_tabs);

    gui_ui_side_bar_label(
        gui,
        "Default " mdi_arrow_left_right " New",
        "Change 'Default' tab to 'New'. Only a visual change.\n"
        "Can be useful if you only store new games in default tab.");
    SIDE_BAR_CHECKBOX(gui, default_tab_is_new);

    gui_ui_side_bar_label(
        gui,
        "Independent views:",
        "Each tab will have its own sorting/column preferences.");
    if(SIDE_BAR_CHECKBOX(gui, independent_tab_views)) {
        gui->ui_state.need_game_index_rebuild = true;
    }

    gui_ui_side_bar_section_end(gui);
}
