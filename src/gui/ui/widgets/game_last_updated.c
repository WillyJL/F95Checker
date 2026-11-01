#include "../_ui.h"

void gui_ui_game_last_updated(gui_t* gui, game_t* game) {
    gui_ui_datestamp(gui, game->last_updated, "Unknown");
}
