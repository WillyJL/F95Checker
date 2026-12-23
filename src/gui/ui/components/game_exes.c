#include "../_ui.h"

#include "game/exe.h"

#define GUI_GAME_EXE_USE_URI  mdi_link_variant " Use URI"
#define GUI_GAME_EXE_USE_DIR  mdi_folder_outline " Use Dir"
#define GUI_GAME_EXE_USE_FILE mdi_file_outline " Use File"

// Ids instead of pointers, games could be removed while picking
typedef struct {
    game_id_t id;
    // Asked one after the other, Python stacks a picker for each
    game_id_array_t next;
    m_string_t uri;
    bool dir;
} gui_game_exe_add_t;

static void gui_ui_game_exe_picker(gui_t* gui, game_t* game, gui_game_exe_add_t* add);

static bool gui_ui_game_exe_dir_picker(game_t* game) {
    return game_type_is_valid(game->type) &&
           (game_type[game->type].category == GAME_CATEGORY_ANIMATIONS ||
            game_type[game->type].category == GAME_CATEGORY_COMICS);
}

// Takes the queue of the previous one
static gui_game_exe_add_t* gui_ui_game_exe_add_init(
    game_id_t id,
    bool dir,
    gui_game_exe_add_t* previous) {
    gui_game_exe_add_t* add = malloc(sizeof(gui_game_exe_add_t));
    add->id = id;
    add->dir = dir;
    m_string_init(add->uri);
    game_id_array_init(add->next);
    if(previous != NULL) game_id_array_swap(add->next, previous->next);
    return add;
}

static void gui_ui_game_exe_add_free(void* ctx) {
    gui_game_exe_add_t* add = ctx;
    game_id_array_clear(add->next);
    m_string_clear(add->uri);
    free(add);
}

static void gui_ui_game_exe_next(gui_t* gui, gui_game_exe_add_t* add) {
    while(!game_id_array_empty_p(add->next)) {
        game_id_t id;
        game_id_array_pop_at(&id, add->next, 0);
        game_ptr* game = game_ptr_dict_get(gui->app->games, id);
        if(game == NULL) continue;
        gui_ui_game_exe_picker(
            gui,
            *game,
            gui_ui_game_exe_add_init(id, gui_ui_game_exe_dir_picker(*game), add));
        return;
    }
}

static void gui_ui_game_exe_selected(gui_t* gui, gui_game_exe_add_t* add, const char* selected) {
    game_ptr* game = game_ptr_dict_get(gui->app->games, add->id);
    if(game == NULL || selected == NULL || selected[0] == '\0') return;
    app_game_exe_add(gui->app, *game, selected);
}

static bool gui_ui_game_exe_uri_content(gui_t* gui, void* ctx) {
    gui_game_exe_add_t* add = ctx;
    gui_ui_input_text(gui, "###exe_uri", NULL, add->uri, ImGuiInputTextFlags_None);
    return false;
}

static void gui_ui_game_exe_uri_ok(gui_t* gui, void* ctx) {
    gui_game_exe_add_t* add = ctx;
    gui_ui_game_exe_selected(gui, add, m_string_get_cstr(add->uri));
}

static void gui_ui_game_exe_uri_closed(gui_t* gui, void* ctx) {
    gui_ui_game_exe_next(gui, ctx);
}

static void gui_ui_game_exe_picked(gui_t* gui, const char* path, int32_t button, void* ctx) {
    gui_game_exe_add_t* add = ctx;
    game_ptr* game = game_ptr_dict_get(gui->app->games, add->id);
    if(button < 0 || game == NULL) {
        gui_ui_game_exe_selected(gui, add, path);
        gui_ui_game_exe_next(gui, add);
        return;
    }
    // The other button is Use Dir or Use File, whichever this picker isn't
    if(button == 0) {
        gui_game_exe_add_t* uri = gui_ui_game_exe_add_init(add->id, add->dir, add);
        m_string_t title;
        m_string_init_printf(title, "Input URI for %s", m_string_get_cstr((*game)->name));
        const gui_popup_button_t buttons[] = {
            {.text = mdi_check " Ok", .func = gui_ui_game_exe_uri_ok, .ctx = uri},
            {.text = mdi_cancel " Cancel"},
        };
        gui_ui_popup_push(
            gui,
            &(gui_popup_params_t){
                .title = m_string_get_cstr(title),
                .id = "game_exe_uri",
                .content = gui_ui_game_exe_uri_content,
                .ctx = uri,
                .ctx_free = gui_ui_game_exe_add_free,
                .on_close = gui_ui_game_exe_uri_closed,
                .buttons = buttons,
                .buttons_count = ARRAY_LEN(buttons),
                .closable = true,
                .weak = true,
            });
        m_string_clear(title);
    } else {
        gui_ui_game_exe_picker(gui, *game, gui_ui_game_exe_add_init(add->id, !add->dir, add));
    }
}

static void gui_ui_game_exe_picker(gui_t* gui, game_t* game, gui_game_exe_add_t* add) {
    m_string_t start_dir;
    m_string_init(start_dir);
    game_exe_start_dir(game, app_exe_base(gui->app), start_dir);
    m_string_t title;
    m_string_init_printf(title, "Select or drop executable for %s", m_string_get_cstr(game->name));
    const char* buttons[] = {
        GUI_GAME_EXE_USE_URI,
        add->dir ? GUI_GAME_EXE_USE_FILE : GUI_GAME_EXE_USE_DIR,
    };
    gui_ui_file_picker_open(
        gui,
        &(gui_file_picker_params_t){
            .title = m_string_get_cstr(title),
            .dir = add->dir,
            .start_dir = m_string_get_cstr(start_dir),
            .callback = gui_ui_game_exe_picked,
            .ctx = add,
            .ctx_free = gui_ui_game_exe_add_free,
            .buttons = buttons,
            .buttons_count = ARRAY_LEN(buttons),
        });
    m_string_clear(title);
    m_string_clear(start_dir);
}

void gui_ui_games_exe_add(gui_t* gui, game_t* const* games, size_t count) {
    if(count == 0) return;
    gui_game_exe_add_t* add = gui_ui_game_exe_add_init(
        games[0]->id,
        gui_ui_game_exe_dir_picker(games[0]),
        NULL);
    for(size_t i = 1; i < count; i++) {
        game_id_array_push_back(add->next, games[i]->id);
    }
    gui_ui_game_exe_picker(gui, games[0], add);
}
