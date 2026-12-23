#include "_app.h"

#include "game/exe.h"

#define PFX "App"

const char* app_exe_base(app_t* app) {
    plat_path_t* base = app->settings->default_exe_dir[PLAT_OS];
    if(base == NULL || plat_path_cstr(base)[0] == '\0') return NULL;
    return plat_path_cstr(base);
}

void app_game_exes_validate(app_t* app, game_t* game) {
    if(game_exe_validate(game, app_exe_base(app))) {
        app_game_changed(app, game, DB_GAMES_COLUMN_executables);
    } else {
        app->games_generation++;
    }
}

void app_games_exes_validate(app_t* app) {
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        app_game_exes_validate(app, pair->value);
    }
}

void app_game_set_installed(app_t* app, game_t* game, bool installed) {
    if(!game_set_installed(game, installed)) return;
    if(installed) {
        m_string_list_t arguments;
        m_string_list_init(arguments);
        m_string_list_push_back(arguments, game->version);
        app_game_add_timeline_event(app, game, GAME_TIMELINE_EVENT_INSTALLED, arguments);
        m_string_list_clear(arguments);
        app_game_changed(app, game, DB_GAMES_COLUMN_updated);
    }
    app_game_changed(app, game, DB_GAMES_COLUMN_installed);
}

void app_game_exe_add(app_t* app, game_t* game, const char* executable) {
    if(!game_exe_add(game, executable, app_exe_base(app))) return;
    PLAT_LOG_D(PFX, "Game %d added executable '%s'", game->id, executable);
    app_game_changed(app, game, DB_GAMES_COLUMN_executables);
    app_game_exes_validate(app, game);
    app_game_set_installed(app, game, true);
}

void app_game_exe_remove(app_t* app, game_t* game, const char* executable) {
    const int32_t index = game_exe_find(game, executable);
    if(index < 0) return;
    m_string_list_it_t it;
    m_string_list_it(it, game->executables);
    for(int32_t i = 0; i < index; i++) {
        m_string_list_next(it);
    }
    m_string_list_remove(game->executables, it);
    app_game_changed(app, game, DB_GAMES_COLUMN_executables);
    app_game_exes_validate(app, game);
}

void app_game_exes_clear(app_t* app, game_t* game) {
    if(m_string_list_empty_p(game->executables)) return;
    m_string_list_reset(game->executables);
    app_game_changed(app, game, DB_GAMES_COLUMN_executables);
    app_game_exes_validate(app, game);
}
