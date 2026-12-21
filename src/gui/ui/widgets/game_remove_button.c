#include "../_ui.h"

void gui_ui_game_remove_button(gui_t* gui, game_t* game) {
    if(ImGui_Button(mdi_trash_can_outline)) {
        gui_ui_games_remove(gui, &game, 1);
    }
}
