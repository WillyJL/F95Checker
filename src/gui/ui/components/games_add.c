#include "../_ui.h"

typedef struct {
    f95zone_thread_match_array_t threads;
    bool force_summary;
    bool open_duplicate;
} gui_games_add_t;

static void gui_ui_games_add_now(
    gui_t* gui,
    f95zone_thread_match_array_ptr threads,
    bool force_summary,
    bool open_duplicate) {
    // To ask for their executables after, the ones not in the library yet
    game_id_array_t new_ids;
    game_id_array_init(new_ids);
    for each(f95zone_thread_match_t*, thread, f95zone_thread_match_array_t, threads) {
        if(game_ptr_dict_get(gui->app->games, (*thread)->id) != NULL) continue;
        bool seen = false;
        for each(game_id_t*, id, game_id_array_t, new_ids) {
            seen |= *id == (*thread)->id;
        }
        if(!seen) game_id_array_push_back(new_ids, (*thread)->id);
    }

    m_string_list_t added;
    m_string_list_init(added);
    m_string_list_t dupes;
    m_string_list_init(dupes);
    app_games_add_threads(gui->app, threads, added, dupes);

    const size_t added_count = m_string_list_size(added);
    const size_t dupes_count = m_string_list_size(dupes);
    game_t* const* duplicate = NULL;
    if(open_duplicate && dupes_count == 1 && added_count == 0) {
        for each(f95zone_thread_match_t*, thread, f95zone_thread_match_array_t, threads) {
            duplicate = game_ptr_dict_get(gui->app->games, (*thread)->id);
            if(duplicate != NULL) break;
        }
    }
    if(duplicate != NULL) {
        gui_ui_game_info_open(gui, *duplicate, NULL);
    } else if(force_summary || dupes_count > 0 || added_count > 1) {
        gui_ui_msgbox_push(gui, app_games_added_msgbox(added, dupes), NULL, 0, NULL, NULL);
    }

    if(gui->app->settings->select_executable_after_add) {
        game_ptr_array_t games;
        game_ptr_array_init(games);
        for each(game_id_t*, id, game_id_array_t, new_ids) {
            game_ptr* game = game_ptr_dict_get(gui->app->games, *id);
            if(game != NULL) game_ptr_array_push_back(games, *game);
        }
        if(!game_ptr_array_empty_p(games)) {
            gui_ui_games_exe_add(gui, game_ptr_array_get(games, 0), game_ptr_array_size(games));
        }
        game_ptr_array_clear(games);
    }

    game_id_array_clear(new_ids);
    m_string_list_clear(added);
    m_string_list_clear(dupes);
}

static void gui_ui_games_add_free(void* ctx) {
    gui_games_add_t* add = ctx;
    f95zone_thread_match_array_clear(add->threads);
    free(add);
}

static void gui_ui_games_add_confirmed(gui_t* gui, void* ctx) {
    gui_games_add_t* add = ctx;
    gui_ui_games_add_now(gui, add->threads, add->force_summary, add->open_duplicate);
}

void gui_ui_games_add(
    gui_t* gui,
    f95zone_thread_match_array_ptr threads,
    bool force_summary,
    bool open_duplicate) {
    const size_t count = f95zone_thread_match_array_size(threads);
    if(count == 0) return;
    if(!gui->app->settings->select_executable_after_add || count == 1) {
        gui_ui_games_add_now(gui, threads, force_summary, open_duplicate);
        return;
    }

    gui_games_add_t* add = malloc(sizeof(gui_games_add_t));
    f95zone_thread_match_array_init_set(add->threads, threads);
    add->force_summary = force_summary;
    add->open_duplicate = open_duplicate;
    m_string_t message;
    m_string_init_printf(
        message,
        "You are about to add %zu games and you have enabled the 'Ask exe on add' setting enabled.\n"
        "This means that you will be asked to select the executable for all %zu games.\n"
        "\n"
        "Do you wish to continue?",
        count,
        count);
    const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Yes", .func = gui_ui_games_add_confirmed, .ctx = add},
        {.text = mdi_cancel " No"},
    };
    gui_ui_msgbox_push(
        gui,
        msgbox_init(MSGBOX_LEVEL_WARN, "Are you sure?", m_string_get_cstr(message)),
        buttons,
        ARRAY_LEN(buttons),
        add,
        gui_ui_games_add_free);
    m_string_clear(message);
}

void gui_ui_games_imports(gui_t* gui) {
    while(!app_import_list_empty_p(gui->app->imports)) {
        app_import_t* import = app_import_list_front(gui->app->imports);
        gui_ui_games_add(gui, (*import)->threads, (*import)->force_summary, false);
        app_import_list_pop_front(NULL, gui->app->imports);
    }
}
