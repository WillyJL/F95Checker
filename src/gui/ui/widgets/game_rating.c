#include "../_ui.h"

void gui_ui_game_rating(gui_t* gui, game_t* game) {
    // Saved once let go, dragging would save every half star otherwise
    if(gui_ui_rating(gui, "###game_rating", &game->rating)) {
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_rating);
    }
}
