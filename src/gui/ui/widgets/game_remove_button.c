#include "../_ui.h"

void gui_ui_game_remove_button(gui_t* gui, game_t* game, const char* label) {
    if(ImGui_Button(label)) {
        gui_ui_games_remove(gui, &game, 1);
    }
}
