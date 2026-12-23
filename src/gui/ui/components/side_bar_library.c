#include "_side_bar.h"

static void gui_ui_side_bar_rebuild_index(gui_t* gui) {
    gui->ui_state.need_game_index_rebuild = true;
}

static void gui_ui_side_bar_custom_game_add(gui_t* gui) {
    game_t* game = app_game_create_custom(gui->app);
    gui_ui_game_info_open(gui, game, NULL);
    if(gui->app->settings->select_executable_after_add) {
        gui_ui_games_exe_add(gui, &game, 1);
    }
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Adding games"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, select_executable_after_add),
        .label = "Ask for executable:",
        .tooltip = "When this is enabled you will be asked to select a game executable right after "
                   "adding the game to F95Checker.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, mark_installed_after_add),
        .label = "Mark installed:",
        .tooltip = "When this is enabled games will be marked as installed by default when first "
                   "added to F95Checker.",
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Custom game:",
        .tooltip = "Add a custom game that is untied from F95zone. Useful for games removed for "
                   "breaking forum rules, or for adding games from other platforms. Custom games "
                   "are not checked for updates and you have to add the core details (name, url, "
                   "version...) yourself. You can later convert a custom game to an F95zone game "
                   "from the info popup.",
        .button = "Add",
        .action = gui_ui_side_bar_custom_game_add,
    },

    SIDE_BAR_GROUP("Removing games"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, show_remove_btn),
        .label = "Show remove button:",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, confirm_on_remove),
        .label = "Ask to confirm:",
        .tooltip = "Asks for confirmation before removing a game, removing a label or closing a "
                   "tab. Removing multiple games at once always asks.",
    },

    SIDE_BAR_GROUP("Tabs"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, filter_all_tabs),
        .label = "Filter all tabs:",
        .action = gui_ui_side_bar_rebuild_index,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, hide_empty_tabs),
        .label = "Hide empty tabs:",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, default_tab_is_new),
        .label = "Default " mdi_arrow_left_right " New:",
        .tooltip = "Change 'Default' tab to 'New'. Only a visual change.\n"
                   "Can be useful if you only store new games in default tab.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, independent_tab_views),
        .label = "Independent views:",
        .tooltip = "Each tab will have its own sorting/column preferences.",
        .action = gui_ui_side_bar_rebuild_index,
    },

    SIDE_BAR_GROUP("Sorting"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, weighted_score),
        .label = "Weighted score:",
        .tooltip = "Use weighted rating algorithm when sorting table by forum score.\n"
                   "You can see the final value used by hovering over the score number.",
        .action = gui_ui_side_bar_rebuild_index,
    },
};
SIDE_BAR_SECTION(side_bar_library, "Library", rows);
