#include "../_ui.h"

#include "_games_list.h"

void gui_ui_games_kanban(gui_t* gui) {
    gui_ui_games_list_tick_columns(gui, gui->app->settings->table_header_outside_list);
    // FIXME: implement kanban view
}
