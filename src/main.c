#include "f95checker.h"

int main(int argc, char** argv) {
    UNUSED(argc);
    UNUSED(argv);
    int ret = 0;
    f95checker_t f95checker;

    plat_init();

    browser_list_init(f95checker.browsers);
    browser_discover_installed(f95checker.browsers);

    f95checker.db = db_init();
    if(f95checker.db == NULL) {
        ret = 1;
        goto exit_db;
    }

    tab_list_init(f95checker.tabs);
    db_load_tabs(f95checker.db, f95checker.tabs);

    label_list_init(f95checker.labels);
    db_load_labels(f95checker.db, f95checker.labels);

    f95checker.settings = settings_init();
    db_load_settings(f95checker.db, f95checker.settings, f95checker.browsers, f95checker.tabs);

    game_ptr_dict_init(f95checker.games);
    db_load_games(f95checker.db, f95checker.games, f95checker.labels, f95checker.tabs);
    settings_after_games_load(f95checker.settings, f95checker.games);

    cookie_dict_init(f95checker.cookies);
    db_load_cookies(f95checker.db, f95checker.cookies);

    f95checker.gui = gui_init(
        f95checker.db,
        f95checker.settings,
        f95checker.games,
        f95checker.labels,
        f95checker.tabs);
    if(f95checker.gui == NULL) {
        ret = 1;
        goto exit_gui;
    }

    // Draw first frame while hidden to avoid flashbang
    gui_tick(f95checker.gui);
    if(!f95checker.gui->background_mode) {
        SDL_ShowWindow(f95checker.gui->window);
    }

    while(!gui_should_close(f95checker.gui)) {
        gui_tick(f95checker.gui);
    }

    gui_free(f95checker.gui);
exit_gui:

    db_free(f95checker.db);

    cookie_dict_clear(f95checker.cookies);

    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, f95checker.games) {
        game_free(pair->value);
    }
    game_ptr_dict_clear(f95checker.games);

    settings_free(f95checker.settings);

    label_list_clear(f95checker.labels);

    tab_list_clear(f95checker.tabs);
exit_db:

    browser_list_clear(f95checker.browsers);

    return ret;
}
