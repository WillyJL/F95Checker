#include "../_ui.h"

void gui_ui_game_set_archived(gui_t* gui, game_t* game, bool archived) {
    if(game->archived == archived) return;
    game->archived = archived;
    app_game_changed(gui->app, game, DB_GAMES_COLUMN_archived);
    if(archived && game->updated) {
        game->updated = false;
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_updated);
    }
}
