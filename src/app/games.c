#include "app.h"

#define PFX "App"

game_t* app_game_create(app_t* app, game_id_t id) {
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

void app_game_changed(app_t* app, game_t* game, db_games_column_t column) {
    db_save_game(app->db, game, column);
    app->games_generation++;
}

void app_game_delete(app_t* app, game_t* game) {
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

void app_game_add_timeline_event(
    app_t* app,
    game_t* game,
    game_timeline_event_type_t type,
    m_string_list_ptr arguments) {
    plat_assert(game_timeline_event_type_is_valid(type));
    m_string_list_t empty;
    m_string_list_init(empty);
    db_create_game_timeline_event(app->db, game, type, arguments != NULL ? arguments : empty);
    m_string_list_clear(empty);
    PLAT_LOG_T(PFX, "Game %d timeline event %s", game->id, game_timeline_event_type[type].name);
}
