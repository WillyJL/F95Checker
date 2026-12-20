#include "f95checker.h"

void app_game_changed(f95checker_t* app, game_t* game, db_games_column_t column) {
    db_save_game(app->db, game, column);
    app->games_generation++;
}
