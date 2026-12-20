#include "f95checker.h"

#define PFX "App"

game_t* app_game_create(f95checker_t* app, game_id_t id) {
    if(id < 0) {
        id = -1;
        for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
            if(pair->key <= id) {
                id = pair->key - 1;
            }
        }
    }
    plat_assert(game_ptr_dict_get(app->games, id) == NULL);

    game_t* game = db_create_game(app->db, id);
    game_ptr_dict_set_at(app->games, game->id, game);
    PLAT_LOG_D(PFX, "Created game %d", game->id);
    app->games_generation++;
    return game;
}

void app_game_changed(f95checker_t* app, game_t* game, db_games_column_t column) {
    db_save_game(app->db, game, column);
    app->games_generation++;
}

void app_game_delete(f95checker_t* app, game_t* game) {
    game_ptr_array_ptr manual_sort_list = app->settings->manual_sort_list;
    for(size_t i = 0; i < game_ptr_array_size(manual_sort_list); i++) {
        if(*game_ptr_array_get(manual_sort_list, i) == game) {
            game_ptr_array_erase(manual_sort_list, i);
            app_setting_changed(app, DB_SETTINGS_COLUMN_manual_sort_list);
            break;
        }
    }

    PLAT_LOG_D(PFX, "Deleting game %d '%s'", game->id, m_string_get_cstr(game->name));
    db_delete_game(app->db, game->id);
    const bool removed = game_ptr_dict_erase(app->games, game->id);
    plat_assert(removed);
    game_free(game);
    app->games_generation++;
}
