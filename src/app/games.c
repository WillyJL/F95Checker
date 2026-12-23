#include "_app.h"

#define PFX "App"

// Below all other ids and 0, like Python
static game_id_t app_game_custom_id(app_t* app) {
    game_id_t id = -1;
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        if(pair->key <= id) {
            id = pair->key - 1;
        }
    }
    return id;
}

game_t* app_game_create(app_t* app, game_id_t id) {
    if(id < 0) {
        id = app_game_custom_id(app);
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
    app_images_game_delete(app, game->id);
    const bool removed = game_ptr_dict_erase(app->games, game->id);
    plat_assert(removed);
    game_free(game);
    app->games_generation++;
}

static void app_game_change_id(app_t* app, game_t* game, game_id_t new_id) {
    plat_assert(game_ptr_dict_get(app->games, new_id) == NULL);
    PLAT_LOG_D(PFX, "Changing game %d id to %d", game->id, new_id);
    db_change_game_id(app->db, game->id, new_id);
    app_images_game_move(app, game->id, new_id);
    app_launches_game_move(app, game->id, new_id);
    const bool removed = game_ptr_dict_erase(app->games, game->id);
    plat_assert(removed);
    game->id = new_id;
    game_ptr_dict_set_at(app->games, new_id, game);
    app->games_generation++;
}

void app_game_make_custom(app_t* app, game_t* game) {
    if(game->custom) return;
    app_game_change_id(app, game, app_game_custom_id(app));
    game->custom = true;
    app_game_changed(app, game, DB_GAMES_COLUMN_custom);
    game_download_list_reset(game->downloads);
    app_game_changed(app, game, DB_GAMES_COLUMN_downloads);
}

const char* app_game_make_f95zone(app_t* app, game_t* game) {
    if(!game->custom) return NULL;
    f95zone_thread_match_array_t threads;
    f95zone_thread_match_array_init(threads);
    f95zone_extract_thread_matches(m_string_get_cstr(game->url), threads);
    const char* error = NULL;
    if(f95zone_thread_match_array_empty_p(threads)) {
        error = "The URL you provided for this game is not a valid F95zone thread link!";
    } else {
        const game_id_t id = (*f95zone_thread_match_array_get(threads, 0))->id;
        game_t* const* other = game_ptr_dict_get(app->games, id);
        if(other != NULL && *other != game) {
            error = "The URL you provided for this game points to another game that is already "
                    "in your list!";
        } else {
            if(id != game->id) {
                app_game_change_id(app, game, id);
            }
            game->custom = false;
            app_game_changed(app, game, DB_GAMES_COLUMN_custom);
            game->status = GAME_STATUS_UNCHECKED;
            app_game_changed(app, game, DB_GAMES_COLUMN_status);
        }
    }
    f95zone_thread_match_array_clear(threads);
    return error;
}

void app_games_move_to_tab(app_t* app, game_t* const* games, size_t count, tab_ptr tab) {
    for(size_t i = 0; i < count; i++) {
        if(games[i]->tab == tab) continue;
        games[i]->tab = tab;
        app_game_changed(app, games[i], DB_GAMES_COLUMN_tab);
    }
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

// Like Python, which does this before the first refresh, while the version is still empty
static void app_game_added(app_t* app, game_t* game) {
    if(app->settings->mark_installed_after_add &&
       !m_string_equal_p(game->installed, game->version)) {
        m_string_set(game->installed, game->version);
        app_game_changed(app, game, DB_GAMES_COLUMN_installed);
    }
    // The gui asks for the executable with select_executable_after_add
}

game_t* app_game_create_custom(app_t* app) {
    game_t* game = app_game_create(app, -1);
    app_game_added(app, game);
    return game;
}

void app_games_add_threads(
    app_t* app,
    f95zone_thread_match_array_ptr threads,
    m_string_list_ptr added,
    m_string_list_ptr dupes) {
    game_id_set_t done;
    game_id_set_init(done);
    for each(f95zone_thread_match_t*, match, f95zone_thread_match_array_t, threads) {
        const game_id_t id = (*match)->id;
        if(game_id_set_get(done, id) != NULL) continue;
        game_id_set_push(done, id);

        game_ptr* existing = game_ptr_dict_get(app->games, id);
        if(existing != NULL) {
            m_string_list_push_back(dupes, (*existing)->name);
            continue;
        }

        game_t* game = app_game_create(app, id);
        if(!m_string_empty_p((*match)->title)) {
            m_string_set(game->name, (*match)->title);
            app_game_changed(app, game, DB_GAMES_COLUMN_name);
        }
        m_string_list_push_back(added, game->name);
        app_game_added(app, game);
    }
    game_id_set_clear(done);
}

static void app_games_added_list(m_string_ptr out, const char* title, m_string_list_ptr names) {
    m_string_cat_cstr(out, title);
    for each(m_string_t*, name, m_string_list_t, names) {
        m_string_cat_cstr(out, "\n - ");
        m_string_cat(out, *name);
    }
}

msgbox_t* app_games_added_msgbox(m_string_list_ptr added, m_string_list_ptr dupes) {
    const size_t added_count = m_string_list_size(added);
    const size_t dupes_count = m_string_list_size(dupes);

    m_string_t message;
    m_string_init(message);
    if(added_count > 0) {
        m_string_printf(
            message,
            "%zu new game%s been added to your library.\n"
            "Make sure to refresh to grab all the game details.",
            added_count,
            added_count == 1 ? " has" : "s have");
    }
    if(added_count > 0 && dupes_count > 0) {
        m_string_cat_cstr(message, "\n\n");
    }
    if(dupes_count > 0) {
        m_string_cat_printf(
            message,
            "%zu duplicate game%s not been re-added.",
            dupes_count,
            dupes_count == 1 ? " has" : "s have");
    }

    msgbox_t* msgbox = msgbox_init(
        dupes_count > 0 ? MSGBOX_LEVEL_WARN : MSGBOX_LEVEL_INFO,
        dupes_count > 0 ? "Duplicate games" : "Added games",
        m_string_get_cstr(message));
    m_string_clear(message);

    if(added_count > 0) {
        app_games_added_list(msgbox->more, "Added:", added);
    }
    if(added_count > 0 && dupes_count > 0) {
        m_string_cat_cstr(msgbox->more, "\n\n");
    }
    if(dupes_count > 0) {
        app_games_added_list(msgbox->more, "Duplicates:", dupes);
    }
    return msgbox;
}
