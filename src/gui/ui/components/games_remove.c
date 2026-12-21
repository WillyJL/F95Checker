#include "../_ui.h"

// Ids instead of pointers, the games could be removed some other way while the msgbox is open
typedef struct {
    gui_t* gui;
    game_id_array_t ids;
} gui_games_remove_t;

static void gui_ui_games_remove_free(void* ctx) {
    gui_games_remove_t* remove = ctx;
    game_id_array_clear(remove->ids);
    free(remove);
}

static void gui_ui_games_remove_now(void* ctx) {
    gui_games_remove_t* remove = ctx;
    for each(game_id_t*, id, game_id_array_t, remove->ids) {
        game_ptr* game = game_ptr_dict_get(remove->gui->app->games, *id);
        if(game != NULL) {
            app_game_delete(remove->gui->app, *game);
        }
    }
    gui_ui_games_remove_free(remove);
}

// Callers are usually drawing the games, so they are removed once the frame is done
static void gui_ui_games_remove_soon(gui_t* gui, void* ctx) {
    const gui_games_remove_t* remove = ctx;
    gui_games_remove_t* copy = malloc(sizeof(gui_games_remove_t));
    copy->gui = gui;
    game_id_array_init_set(copy->ids, remove->ids);
    plat_run_soon(gui_ui_games_remove_now, copy);
}

void gui_ui_games_remove(gui_t* gui, game_t* const* games, size_t count) {
    gui_games_remove_t* remove = malloc(sizeof(gui_games_remove_t));
    remove->gui = gui;
    game_id_array_init(remove->ids);
    for(size_t i = 0; i < count; i++) {
        game_id_array_push_back(remove->ids, games[i]->id);
    }

    if(count == 1 && !gui->app->settings->confirm_on_remove) {
        plat_run_soon(gui_ui_games_remove_now, remove);
        return;
    }

    m_string_t message;
    m_string_init_printf(
        message,
        "You are removing %s from your list:\n",
        count == 1 ? "this game" : "these games");
    for(size_t i = 0; i < count; i++) {
        m_string_cat(message, games[i]->name);
        m_string_push_back(message, '\n');
    }
    m_string_cat_cstr(message, "Are you sure you want to do this?");
    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_WARN,
        count == 1 ? "Remove game" : "Remove games",
        m_string_get_cstr(message));
    m_string_clear(message);

    const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Yes", .func = gui_ui_games_remove_soon, .ctx = remove},
        {.text = mdi_cancel " No"},
    };
    gui_ui_msgbox_push(gui, msgbox, buttons, ARRAY_LEN(buttons), remove, gui_ui_games_remove_free);
}
