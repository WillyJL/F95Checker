#include "../_ui.h"

void gui_ui_game_added_on(gui_t* gui, game_t* game) {
    gui_ui_datestamp(gui, game->added_on, NULL);
}
