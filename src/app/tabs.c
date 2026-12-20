#include "f95checker.h"

#define PFX "App"

tab_ptr app_tab_create(f95checker_t* app) {
    tab_t tab;
    tab_init(tab);
    db_create_tab(app->db, tab);
    tab_list_push_back_move(app->tabs, &tab);
    tab_ptr new_tab = *tab_list_back(app->tabs);
    PLAT_LOG_D(PFX, "Created tab %d", new_tab->id);

    app_tabs_update_positions(app);
    app->games_generation++;
    return new_tab;
}

void app_tab_changed(f95checker_t* app, tab_ptr tab, db_tabs_column_t column) {
    db_save_tab(app->db, tab, column);
}

static void app_tab_find(f95checker_t* app, tab_ptr tab, tab_list_it_t it) {
    for(tab_list_it(it, app->tabs); !tab_list_end_p(it); tab_list_next(it)) {
        if(*tab_list_cref(it) == tab) return;
    }
    plat_crash("Tab %d not in list", tab->id);
}

void app_tab_move_after(f95checker_t* app, tab_ptr tab, tab_ptr after) {
    tab_list_it_t it;
    app_tab_find(app, tab, it);
    tab_list_it_t after_it;
    app_tab_find(app, after, after_it);

    PLAT_LOG_D(PFX, "Moving tab %d after tab %d", tab->id, after->id);
    tab_list_splice_at(app->tabs, after_it, app->tabs, it);
    app_tabs_update_positions(app);
}

void app_tab_delete(f95checker_t* app, tab_ptr tab) {
    PLAT_LOG_D(PFX, "Deleting tab %d '%s'", tab->id, m_string_get_cstr(tab->name));
    size_t games_count = 0;
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        if(pair->value->tab == tab) {
            pair->value->tab = NULL;
            app_game_changed(app, pair->value, DB_GAMES_COLUMN_tab);
            games_count++;
        }
    }
    if(app->settings->display_tab == tab) {
        app->settings->display_tab = NULL;
        app_setting_changed(app, DB_SETTINGS_COLUMN_display_tab);
    }

    PLAT_LOG_T(PFX, "Removed tab %d from %zu games", tab->id, games_count);
    db_delete_tab(app->db, tab->id);

    tab_list_it_t it;
    app_tab_find(app, tab, it);
    tab_list_remove(app->tabs, it);

    app_tabs_update_positions(app);
    app->games_generation++;
}

void app_tabs_update_positions(f95checker_t* app) {
    int32_t i = -1;
    for each(tab_t*, tab, tab_list_t, app->tabs) {
        if((*tab)->position != ++i) {
            PLAT_LOG_T(PFX, "Tab %d position %d -> %d", (*tab)->id, (*tab)->position, i);
            (*tab)->position = i;
            app_tab_changed(app, *tab, DB_TABS_COLUMN_position);
        }
    }
}
