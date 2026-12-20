#include "f95checker.h"

#define PFX "App"

f95checker_t* app_init() {
    PLAT_LOG_D(PFX, "Initializing...");
    f95checker_t* app = malloc(sizeof(f95checker_t));
    app->gui = NULL;

    browser_list_init(app->browsers);
    browser_discover_installed(app->browsers);

    app->db = db_init();
    if(app->db == NULL) {
        browser_list_clear(app->browsers);
        free(app);
        return NULL;
    }

    tab_list_init(app->tabs);
    db_load_tabs(app->db, app->tabs);
    app_tabs_update_positions(app);

    label_list_init(app->labels);
    db_load_labels(app->db, app->labels);
    app_labels_update_positions(app);

    app->settings = settings_init();
    db_load_settings(app->db, app->settings, app->browsers, app->tabs);

    game_ptr_dict_init(app->games);
    db_load_games(app->db, app->games, app->labels, app->tabs);
    settings_after_games_load(app->settings, app->games);

    cookie_dict_init(app->cookies);
    db_load_cookies(app->db, app->cookies);

    app->games_generation = 0;
    return app;
}

void app_free(f95checker_t* app) {
    PLAT_LOG_D(PFX, "Freeing...");
    db_free(app->db);

    cookie_dict_clear(app->cookies);

    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        game_free(pair->value);
    }
    game_ptr_dict_clear(app->games);

    settings_free(app->settings);

    label_list_clear(app->labels);

    tab_list_clear(app->tabs);

    browser_list_clear(app->browsers);

    free(app);
}
