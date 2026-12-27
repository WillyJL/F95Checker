#include "../_ui.h"

#include "game/exe.h"

#define GUI_GAME_EXE_USE_URI  mdi_link_variant " Use URI"
#define GUI_GAME_EXE_USE_DIR  mdi_folder_outline " Use Dir"
#define GUI_GAME_EXE_USE_FILE mdi_file_outline " Use File"

typedef enum {
    GUI_GAME_EXE_THEN_NONE,
    GUI_GAME_EXE_THEN_LAUNCH,
    GUI_GAME_EXE_THEN_OPEN_FOLDER,
} gui_game_exe_then_t;

// Ids instead of pointers, games could be removed while picking
typedef struct {
    game_id_t id;
    // What to do with the picked one, like the callbacks of Python's add_game_exe()
    gui_game_exe_then_t then;
    // Removed once another one is picked, empty for none
    m_string_t replace;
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
    add->then = GUI_GAME_EXE_THEN_NONE;
    m_string_init(add->replace);
    if(previous != NULL) {
        game_id_array_swap(add->next, previous->next);
        add->then = previous->then;
        m_string_set(add->replace, previous->replace);
    }
    return add;
}

static void gui_ui_game_exe_add_free(void* ctx) {
    gui_game_exe_add_t* add = ctx;
    game_id_array_clear(add->next);
    m_string_clear(add->uri);
    m_string_clear(add->replace);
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
    if(!m_string_empty_p(add->replace)) {
        app_game_exe_remove(gui->app, *game, m_string_get_cstr(add->replace));
    }
    switch(add->then) {
    case GUI_GAME_EXE_THEN_NONE:
        break;
    case GUI_GAME_EXE_THEN_LAUNCH:
        app_game_launch(gui->app, *game, selected);
        break;
    case GUI_GAME_EXE_THEN_OPEN_FOLDER:
        app_game_open_folder(gui->app, *game, selected);
        break;
    }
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

static void gui_ui_game_exe_add_then(
    gui_t* gui,
    game_t* game,
    gui_game_exe_then_t then,
    const char* replace) {
    gui_game_exe_add_t* add = gui_ui_game_exe_add_init(
        game->id,
        gui_ui_game_exe_dir_picker(game),
        NULL);
    add->then = then;
    if(replace != NULL) m_string_set(add->replace, replace);
    gui_ui_game_exe_picker(gui, game, add);
}

typedef struct {
    game_id_t id;
    bool folder;
    m_string_t executable;
} gui_game_exe_choice_t;

static gui_game_exe_choice_t* gui_ui_game_exe_choice_init(
    game_id_t id,
    bool folder,
    const char* executable) {
    gui_game_exe_choice_t* choice = malloc(sizeof(gui_game_exe_choice_t));
    choice->id = id;
    choice->folder = folder;
    m_string_init_set(choice->executable, executable != NULL ? executable : "");
    return choice;
}

static void gui_ui_game_exe_choice_free(void* ctx) {
    gui_game_exe_choice_t* choice = ctx;
    m_string_clear(choice->executable);
    free(choice);
}

static void gui_ui_game_exe_choice_add(gui_t* gui, void* ctx) {
    gui_game_exe_choice_t* choice = ctx;
    game_ptr* game = game_ptr_dict_get(gui->app->games, choice->id);
    if(game == NULL) return;
    gui_ui_game_exe_add_then(
        gui,
        *game,
        choice->folder ? GUI_GAME_EXE_THEN_OPEN_FOLDER : GUI_GAME_EXE_THEN_LAUNCH,
        m_string_empty_p(choice->executable) ? NULL : m_string_get_cstr(choice->executable));
}

static bool gui_ui_game_exe_choose_content(gui_t* gui, void* ctx) {
    gui_game_exe_choice_t* choice = ctx;
    game_ptr* game = game_ptr_dict_get(gui->app->games, choice->id);
    if(game == NULL) return true;
    ImGui_TextUnformatted(
        choice->folder ?
            "Click one of the executables to open its folder, or Cancel to not do anything.\n\n" :
            "Click one of the executables to launch it, or Cancel to not do anything.\n\n");
    int32_t i = 0;
    for each(m_string_t*, executable, m_string_list_t, (*game)->executables) {
        ImGui_PushIDInt(i++);
        // Choosing one to launch looks like its play button
        const int32_t colors = choice->folder ? 0 :
                                                gui_ui_game_launch_style(
                                                    gui,
                                                    *game,
                                                    m_string_get_cstr(*executable),
                                                    NULL);
        const bool clicked = ImGui_SelectableEx(
            m_string_get_cstr(*executable),
            false,
            0,
            (ImVec2){});
        ImGui_PopStyleColorEx(colors);
        ImGui_PopID();
        if(!clicked) continue;
        if(choice->folder) {
            app_game_open_folder(gui->app, *game, m_string_get_cstr(*executable));
        } else {
            app_game_launch(gui->app, *game, m_string_get_cstr(*executable));
        }
        return true;
    }
    return false;
}

// Python's launch_game() and open_game_folder()
static void gui_ui_game_exe_use(gui_t* gui, game_t* game, const char* executable, bool folder) {
    app_game_exes_validate(gui->app, game);
    if(executable == NULL && m_string_list_size(game->executables) == 1) {
        executable = m_string_get_cstr(*m_string_list_front(game->executables));
    }
    if(executable != NULL) {
        if(folder) {
            app_game_open_folder(gui->app, game, executable);
        } else {
            app_game_launch(gui->app, game, executable);
        }
        return;
    }

    gui_game_exe_choice_t* choice = gui_ui_game_exe_choice_init(game->id, folder, NULL);
    if(m_string_list_empty_p(game->executables)) {
        if(!folder) {
            gui_ui_game_exe_choice_add(gui, choice);
            gui_ui_game_exe_choice_free(choice);
            return;
        }
        const gui_popup_button_t buttons[] = {
            {.text = mdi_check " Yes", .func = gui_ui_game_exe_choice_add, .ctx = choice},
            {.text = mdi_cancel " No"},
        };
        gui_ui_msgbox_push(
            gui,
            msgbox_init(
                MSGBOX_LEVEL_WARN,
                "Exe not selected",
                "You did not select an executable for this game, so\n"
                "opening its folder is not possible.\n"
                "\n"
                "Do you want to select it now?"),
            buttons,
            ARRAY_LEN(buttons),
            choice,
            gui_ui_game_exe_choice_free);
        return;
    }

    m_string_t title;
    m_string_init_printf(
        title,
        "Choose %s for %s",
        folder ? "Folder" : "Exe",
        m_string_get_cstr(game->name));
    const gui_popup_button_t buttons[] = {
        {.text = mdi_cancel " Cancel"},
    };
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = m_string_get_cstr(title),
            .id = "game_exe_choose",
            .content = gui_ui_game_exe_choose_content,
            .ctx = choice,
            .ctx_free = gui_ui_game_exe_choice_free,
            .buttons = buttons,
            .buttons_count = ARRAY_LEN(buttons),
            .closable = true,
            .weak = true,
        });
    m_string_clear(title);
}

void gui_ui_game_launch(gui_t* gui, game_t* game, const char* executable) {
    gui_ui_game_exe_use(gui, game, executable, false);
}

void gui_ui_game_open_folder(gui_t* gui, game_t* game, const char* executable) {
    gui_ui_game_exe_use(gui, game, executable, true);
}

void gui_ui_game_exes_copy(gui_t* gui, game_t* const* games, size_t count, const char* executable) {
    m_string_t text;
    m_string_init(text);
    m_string_t path;
    m_string_init(path);
    const char* base = app_exe_base(gui->app);
    for(size_t i = 0; i < count; i++) {
        for each(m_string_t*, exe, m_string_list_t, games[i]->executables) {
            if(executable != NULL && !m_string_equal_cstr_p(*exe, executable)) continue;
            game_exe_resolve(m_string_get_cstr(*exe), base, path);
            if(!m_string_empty_p(text)) m_string_push_back(text, '\n');
            m_string_cat(text, path);
        }
    }
    ImGui_SetClipboardText(m_string_get_cstr(text));
    m_string_clear(path);
    m_string_clear(text);
}

void gui_ui_game_exes_missing(gui_t* gui) {
    while(!app_exe_missing_list_empty_p(gui->app->exes_missing)) {
        const app_exe_missing_t* missing = app_exe_missing_list_front(gui->app->exes_missing);
        const bool folder = (*missing)->folder;
        gui_game_exe_choice_t* choice = gui_ui_game_exe_choice_init(
            (*missing)->id,
            folder,
            m_string_get_cstr((*missing)->executable));
        app_exe_missing_list_pop_front(NULL, gui->app->exes_missing);
        const gui_popup_button_t buttons[] = {
            {.text = mdi_check " Yes", .func = gui_ui_game_exe_choice_add, .ctx = choice},
            {.text = mdi_cancel " No"},
        };
        gui_ui_msgbox_push(
            gui,
            msgbox_init(
                MSGBOX_LEVEL_WARN,
                folder ? "Folder not found" : "File not found",
                folder ? "The parent folder for the game executable could not be found.\n"
                         "\n"
                         "Do you want to select another executable?" :
                         "The selected executable could not be found.\n"
                         "\n"
                         "Do you want to select another one?"),
            buttons,
            ARRAY_LEN(buttons),
            choice,
            gui_ui_game_exe_choice_free);
    }
}
