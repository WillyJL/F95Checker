#define TEST_SUITE "file_picker"
#include "gui_env.h"

#include "gui/ui/components/_file_picker.h"

#include <dcimgui/dcimgui_internal.h>

static void picker_touch(plat_path_t* dir, const char* name, bool is_dir) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    if(is_dir) {
        plat_path_mkdir(path, false);
    } else {
        plat_path_write_raw(path, "", 0);
    }
    plat_path_free(path);
}

static void picker_fill(plat_path_t* dir) {
    picker_touch(dir, "b.txt", false);
    picker_touch(dir, "A.txt", false);
    picker_touch(dir, "c", true);
    picker_touch(dir, "B", true);
}

static const char* picker_entry(gui_file_listing_t* listing, size_t i) {
    return m_string_get_cstr((*gui_file_entry_array_get(listing->entries, i))->name);
}

TEST(listing) {
    plat_path_t* dir = test_temp_dir_init();
    picker_fill(dir);
    plat_path_t* file = plat_path_dup(dir);
    plat_path_join(file, "b.txt");
    plat_path_t* missing = plat_path_dup(dir);
    plat_path_join(missing, "missing");
    plat_path_t* sub = plat_path_dup(dir);
    plat_path_join(sub, "c");
    plat_path_t* up = plat_path_dup(sub);
    plat_path_join(up, "..");
    gui_file_listing_t listing;
    gui_file_listing_init(&listing);

    // Folders first, by name ignoring case
    gui_file_listing_load(&listing, plat_path_cstr(dir), NULL);
    const size_t count = gui_file_entry_array_size(listing.entries);
    const bool error = listing.error;
    const bool same_dir = strcmp(m_string_get_cstr(listing.dir), plat_path_cstr(dir)) == 0;
    const bool b_dir = (*gui_file_entry_array_get(listing.entries, 0))->dir;
    const bool a_file = !(*gui_file_entry_array_get(listing.entries, 2))->dir;
    char order[64];
    snprintf(
        order,
        sizeof(order),
        "%s,%s,%s,%s",
        picker_entry(&listing, 0),
        picker_entry(&listing, 1),
        picker_entry(&listing, 2),
        picker_entry(&listing, 3));

    // Files list their folder, missing paths keep the current one
    gui_file_listing_load(&listing, plat_path_cstr(file), NULL);
    const bool file_dir = strcmp(m_string_get_cstr(listing.dir), plat_path_cstr(dir)) == 0;
    gui_file_listing_load(&listing, plat_path_cstr(missing), plat_path_cstr(sub));
    const bool missing_current = strcmp(m_string_get_cstr(listing.dir), plat_path_cstr(sub)) == 0;
    const size_t empty_count = gui_file_entry_array_size(listing.entries);
    const bool empty_error = listing.error;

    // Going up is normalized
    gui_file_listing_load(&listing, plat_path_cstr(up), NULL);
    const bool up_dir = strcmp(m_string_get_cstr(listing.dir), plat_path_cstr(dir)) == 0;

    // Nothing usable is the working directory
    gui_file_listing_load(&listing, plat_path_cstr(missing), NULL);
    char* cwd = SDL_GetCurrentDirectory();
    m_string_t cwd_str;
    m_string_init_set(cwd_str, cwd);
    SDL_free(cwd);
    if(m_string_size(cwd_str) > 1 && m_string_end_with_str_p(cwd_str, "/")) {
        m_string_left(cwd_str, m_string_size(cwd_str) - 1);
    }
    const bool is_cwd = m_string_equal_p(listing.dir, cwd_str);
    m_string_clear(cwd_str);

    gui_file_listing_clear(&listing);
    plat_path_free(up);
    plat_path_free(sub);
    plat_path_free(missing);
    plat_path_free(file);
    test_temp_dir_free(dir);
    CHECK_INT(count, 4);
    CHECK(!error);
    CHECK(same_dir);
    CHECK(b_dir);
    CHECK(a_file);
    CHECK_STR(order, "B,c,A.txt,b.txt");
    CHECK(file_dir);
    CHECK(missing_current);
    CHECK_INT(empty_count, 0);
    CHECK(!empty_error);
    CHECK(up_dir);
    CHECK(is_cwd);
}

TEST(filter_match) {
    CHECK(gui_file_picker_filter_match("Game.EXE", ""));
    CHECK(gui_file_picker_filter_match("Game.EXE", "exe"));
    CHECK(gui_file_picker_filter_match("Game.EXE", "gAmE"));
    CHECK(!gui_file_picker_filter_match("Game.EXE", "sh"));
}

typedef struct {
    plat_path_t* dir;
    int32_t calls;
    m_string_t path;
    bool has_path;
    int32_t button;
    bool freed;
} picker_result_t;

static void picker_callback(gui_t* gui, const char* path, int32_t button, void* ctx) {
    UNUSED(gui);
    picker_result_t* result = ctx;
    result->calls++;
    result->has_path = path != NULL;
    m_string_set_cstr(result->path, path != NULL ? path : "");
    result->button = button;
}

static void picker_ctx_free(void* ctx) {
    picker_result_t* result = ctx;
    result->freed = true;
}

static const char* const picker_buttons[] = {"Use URI"};

static void picker_env_init_buttons(
    gui_env_t* env,
    picker_result_t* result,
    bool dir,
    const char* const* buttons,
    size_t buttons_count) {
    gui_env_init(env, NULL);
    result->dir = test_temp_dir_init();
    picker_fill(result->dir);
    result->calls = 0;
    m_string_init(result->path);
    result->has_path = false;
    result->button = -2;
    result->freed = false;
    gui_ui_file_picker_open(
        &env->gui,
        &(gui_file_picker_params_t){
            .title = "Select or drop a file",
            .dir = dir,
            .start_dir = plat_path_cstr(result->dir),
            .callback = picker_callback,
            .ctx = result,
            .ctx_free = picker_ctx_free,
            .buttons = buttons,
            .buttons_count = buttons_count,
        });
}

static void picker_env_init(gui_env_t* env, picker_result_t* result, bool dir) {
    picker_env_init_buttons(env, result, dir, picker_buttons, ARRAY_LEN(picker_buttons));
}

static void picker_env_free(gui_env_t* env, picker_result_t* result) {
    gui_env_free(env);
    plat_run_tick();
    test_temp_dir_free(result->dir);
    m_string_clear(result->path);
}

static void picker_env_draw(gui_env_t* env) {
    gui_ui_popups(&env->gui);
}

// Until the listing is loaded, false if it takes too long
static bool picker_env_wait(gui_env_t* env) {
    for(int32_t i = 0; i < 1000; i++) {
        plat_run_tick();
        gui_env_frame(env);
        gui_file_picker_t* picker = env->gui.ui_state.file_picker;
        if(picker != NULL && picker->job == NULL) {
            gui_env_frames(env, 2);
            return true;
        }
        plat_time_sleep_ms(1);
    }
    return false;
}

// Middle of a row in the file list, the only child window of the picker
static ImVec2 picker_env_row(size_t row) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        const ImGuiWindow* window = ctx->Windows.Data[i];
        if(!window->Active || (window->Flags & ImGuiWindowFlags_ChildWindow) == 0 ||
           strstr(window->RootWindow->Name, "popup_file_picker") == NULL) {
            continue;
        }
        const float32_t line = ImGui_GetTextLineHeight() + ctx->Style.ItemSpacing.y;
        return (ImVec2){
            window->Pos.x + window->Size.x / 2,
            window->Pos.y + ctx->Style.WindowPadding.y + line * row + line / 2,
        };
    }
    return (ImVec2){-1.0f, -1.0f};
}

static void picker_env_double_click(gui_env_t* env, ImVec2 pos) {
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    gui_env_frame(env);
    for(int32_t i = 0; i < 2; i++) {
        ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
        gui_env_frame(env);
        ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
        gui_env_frame(env);
    }
    gui_env_frames(env, 2);
}

TEST(double_click) {
    gui_env_t env;
    picker_result_t result;
    picker_env_init(&env, &result, false);
    env.draw = picker_env_draw;
    const bool loaded = picker_env_wait(&env);

    // Folders go into them, files are picked
    picker_env_double_click(&env, picker_env_row(1));
    const bool went = picker_env_wait(&env);
    gui_file_picker_t* picker = env.gui.ui_state.file_picker;
    const bool in_c = picker != NULL && m_string_end_with_str_p(picker->listing.dir, "c");
    if(picker != NULL) {
        m_string_set_cstr(picker->location, plat_path_cstr(result.dir));
        gui_file_picker_load(picker, plat_path_cstr(result.dir), true);
    }
    const bool back = picker_env_wait(&env);
    picker_env_double_click(&env, picker_env_row(2));
    const bool closed = env.gui.ui_state.file_picker == NULL;
    plat_path_t* expected = plat_path_dup(result.dir);
    plat_path_join(expected, "A.txt");
    const bool picked = strcmp(m_string_get_cstr(result.path), plat_path_cstr(expected)) == 0;
    plat_path_free(expected);

    const int32_t calls = result.calls;
    const int32_t button = result.button;
    const bool freed = result.freed;
    picker_env_free(&env, &result);
    CHECK(loaded);
    CHECK(went);
    CHECK(in_c);
    CHECK(back);
    CHECK(closed);
    CHECK_INT(calls, 1);
    CHECK(picked);
    CHECK_INT(button, -1);
    CHECK(freed);
}

TEST(cancel) {
    gui_env_t env;
    picker_result_t result;
    picker_env_init(&env, &result, false);
    env.draw = picker_env_draw;
    picker_env_wait(&env);
    gui_env_key(&env, ImGuiKey_Escape);

    const bool closed = env.gui.ui_state.file_picker == NULL;
    const int32_t calls = result.calls;
    const bool has_path = result.has_path;
    const int32_t button = result.button;
    picker_env_free(&env, &result);
    CHECK(closed);
    CHECK_INT(calls, 1);
    CHECK(!has_path);
    CHECK_INT(button, -1);
}

// Sweeps along the bottom row until the button is hovered and clicks it, false if not found
static bool picker_env_click_button(gui_env_t* env, const char* label) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    const ImGuiWindow* popup = NULL;
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        const ImGuiWindow* window = ctx->Windows.Data[i];
        if(window->Active && (window->Flags & ImGuiWindowFlags_ChildWindow) == 0 &&
           strstr(window->Name, "###popup_file_picker") != NULL) {
            popup = window;
        }
    }
    if(popup == NULL) return false;
    const ImGuiID id = ImGui_GetIDWithSeedStr(label, NULL, popup->ID);
    const float32_t y = popup->Pos.y + popup->Size.y - ctx->Style.WindowPadding.y -
                        ImGui_GetFrameHeight() / 2;
    for(float32_t x = popup->Pos.x; x < popup->Pos.x + popup->Size.x; x += 4.0f) {
        ImGuiIO_AddMousePosEvent(env->gui.io, x, y);
        gui_env_frame(env);
        if(ctx->HoveredId == id) {
            ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
            gui_env_frame(env);
            ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
            gui_env_frames(env, 2);
            return true;
        }
    }
    return false;
}

// Picking with the button, which is in a disabled block while nothing can be picked
TEST(ok) {
    gui_env_t env;
    picker_result_t result;
    picker_env_init_buttons(&env, &result, true, NULL, 0);
    env.draw = picker_env_draw;
    picker_env_wait(&env);
    const bool clicked = picker_env_click_button(&env, mdi_check " Ok");

    const bool closed = env.gui.ui_state.file_picker == NULL;
    const bool picked = strcmp(m_string_get_cstr(result.path), plat_path_cstr(result.dir)) == 0;
    const int32_t calls = result.calls;
    picker_env_free(&env, &result);
    CHECK(clicked);
    CHECK(closed);
    CHECK_INT(calls, 1);
    CHECK(picked);
}

TEST(drop) {
    gui_env_t env;
    picker_result_t result;
    picker_env_init(&env, &result, true);
    env.draw = picker_env_draw;
    picker_env_wait(&env);

    // Picking folders, so files are refused
    plat_path_t* file = plat_path_dup(result.dir);
    plat_path_join(file, "b.txt");
    plat_path_t* sub = plat_path_dup(result.dir);
    plat_path_join(sub, "c");
    const bool took_file = gui_ui_file_picker_drop(&env.gui, plat_path_cstr(file));
    const bool took_dir = gui_ui_file_picker_drop(&env.gui, plat_path_cstr(sub));
    gui_env_frames(&env, 2);
    const bool picked = strcmp(m_string_get_cstr(result.path), plat_path_cstr(sub)) == 0;

    // Not when closed
    const bool took_closed = gui_ui_file_picker_drop(&env.gui, plat_path_cstr(sub));

    const int32_t calls = result.calls;
    plat_path_free(sub);
    plat_path_free(file);
    picker_env_free(&env, &result);
    CHECK(!took_file);
    CHECK(took_dir);
    CHECK(picked);
    CHECK(!took_closed);
    CHECK_INT(calls, 1);
}

TEST(replaced) {
    gui_env_t env;
    picker_result_t result;
    picker_env_init(&env, &result, false);
    env.draw = picker_env_draw;
    gui_env_frames(&env, 2);

    // Replaced while still loading, the old listing is cancelled
    picker_result_t second;
    second.calls = 0;
    second.freed = false;
    m_string_init(second.path);
    gui_ui_file_picker_open(
        &env.gui,
        &(gui_file_picker_params_t){
            .title = "Another",
            .start_dir = plat_path_cstr(result.dir),
            .callback = picker_callback,
            .ctx = &second,
            .ctx_free = picker_ctx_free,
        });
    const bool loaded = picker_env_wait(&env);
    const bool first_freed = result.freed;
    const int32_t first_calls = result.calls;

    gui_env_free(&env);
    plat_run_tick();
    const bool second_freed = second.freed;
    const int32_t second_calls = second.calls;
    m_string_clear(second.path);
    test_temp_dir_free(result.dir);
    m_string_clear(result.path);
    CHECK(loaded);
    CHECK(first_freed);
    CHECK_INT(first_calls, 0);
    CHECK(second_freed);
    CHECK_INT(second_calls, 0);
}

TEST(typing_filters) {
    gui_env_t env;
    picker_result_t result;
    picker_env_init(&env, &result, false);
    env.draw = picker_env_draw;
    picker_env_wait(&env);

    // Goes to the filter box without clicking it first
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "TXT");
    gui_env_frames(&env, 3);
    const bool typed = m_string_equal_cstr_p(env.gui.ui_state.file_picker->filter, "TXT");

    picker_env_free(&env, &result);
    CHECK(typed);
}

static float32_t picker_env_width(void) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        const ImGuiWindow* window = ctx->Windows.Data[i];
        if(window->Active && strstr(window->Name, "###popup_file_picker") != NULL) {
            return window->Size.x;
        }
    }
    return -1.0f;
}

// A long selected name is cut short instead of pushing the filter bar past the list
TEST(long_selected_name) {
    gui_env_t env;
    picker_result_t result;
    picker_env_init(&env, &result, false);
    env.draw = picker_env_draw;
    picker_env_wait(&env);
    const float32_t width = picker_env_width();

    char name[201];
    memset(name, 'a', sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    picker_touch(result.dir, name, false);
    gui_file_picker_t* picker = env.gui.ui_state.file_picker;
    gui_file_picker_load(picker, m_string_get_cstr(picker->listing.dir), false);
    picker_env_wait(&env);
    m_string_set_cstr(picker->selected, name);
    gui_env_frames(&env, 3);
    const float32_t long_width = picker_env_width();

    picker_env_free(&env, &result);
    CHECK(width > 0.0f);
    CHECK_FLOAT(long_width, width);
}

// Whether clicking there on the bottom row starts typing in the filter bar, x is along the list
static bool picker_env_filter_at(gui_env_t* env, float32_t x) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    const ImGuiWindow* popup = NULL;
    const ImGuiWindow* list = NULL;
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        const ImGuiWindow* window = ctx->Windows.Data[i];
        if(!window->Active || strstr(window->RootWindow->Name, "popup_file_picker") == NULL) {
            continue;
        }
        if(window->Flags & ImGuiWindowFlags_ChildWindow) {
            list = window;
        } else {
            popup = window;
        }
    }
    if(popup == NULL || list == NULL) return false;
    const ImVec2 pos = {
        list->Pos.x + list->Size.x * x,
        popup->Pos.y + popup->Size.y - ctx->Style.WindowPadding.y - ImGui_GetFrameHeight() / 2,
    };
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    gui_env_frame(env);
    const ImGuiID filter = ImGui_GetIDWithSeedStr("###filter_bar", NULL, popup->ID);
    return ctx->ActiveId == filter;
}

// At most the last quarter of the list after the selected text, which gets at least a quarter,
// shrinking with wide buttons and below them with half the list each once it gets too small
TEST(filter_bar_position) {
    static const char* const medium[] = {"A custom button with a long label, and more text here"};
    static const char* const wide[] = {
        "A custom button with a long label",
        "Another one that is long too",
    };
    const struct {
        const char* const* buttons;
        size_t count;
        // Along the list, where it doesn't start yet and where it's there
        float32_t before;
        float32_t inside;
    } cases[] = {
        {picker_buttons, ARRAY_LEN(picker_buttons), 0.70f, 0.80f},
        {medium, ARRAY_LEN(medium), 0.80f, 0.90f},
        {wide, ARRAY_LEN(wide), 0.45f, 0.55f},
    };
    for(size_t i = 0; i < ARRAY_LEN(cases); i++) {
        gui_env_t env;
        picker_result_t result;
        picker_env_init_buttons(&env, &result, false, cases[i].buttons, cases[i].count);
        env.draw = picker_env_draw;
        picker_env_wait(&env);
        const bool before = picker_env_filter_at(&env, cases[i].before);
        const bool inside = picker_env_filter_at(&env, cases[i].inside);
        const bool end = picker_env_filter_at(&env, 0.98f);
        const bool past = picker_env_filter_at(&env, 1.02f);
        picker_env_free(&env, &result);
        CHECK(!before);
        CHECK(inside);
        CHECK(end);
        CHECK(!past);
    }
}

static void exes_env_draw(gui_env_t* env) {
    gui_ui_popups(&env->gui);
}

// Picked for one game after the other, then the next picker opens
TEST(game_exes_add) {
    gui_env_t env;
    gui_env_init(&env, exes_env_draw);
    game_t* games[] = {app_game_create(env.app, 1), app_game_create(env.app, 2)};
    game_t* comic = app_game_create(env.app, 3);
    comic->type = GAME_TYPE_COMICS;
    m_string_set(games[0]->version, "1.0");
    plat_path_t* file = plat_path_dup(env.dir);
    plat_path_join(file, "game.sh");
    plat_path_write_raw(file, "", 0);

    gui_ui_games_exe_add(&env.gui, games, ARRAY_LEN(games));
    picker_env_wait(&env);
    const bool first_file = env.gui.ui_state.file_picker != NULL &&
                            !env.gui.ui_state.file_picker->dir_picker;
    gui_ui_file_picker_drop(&env.gui, plat_path_cstr(file));
    gui_env_frames(&env, 2);
    picker_env_wait(&env);
    const bool second_open = env.gui.ui_state.file_picker != NULL;
    gui_ui_file_picker_drop(&env.gui, plat_path_cstr(file));
    gui_env_frames(&env, 2);
    const bool all_closed = env.gui.ui_state.file_picker == NULL;

    // Comics pick folders
    gui_ui_games_exe_add(&env.gui, &comic, 1);
    picker_env_wait(&env);
    const bool comic_dir = env.gui.ui_state.file_picker != NULL &&
                           env.gui.ui_state.file_picker->dir_picker;

    const size_t first_count = m_string_list_size(games[0]->executables);
    const size_t second_count = m_string_list_size(games[1]->executables);
    const bool installed = m_string_equal_cstr_p(games[0]->installed, "1.0");
    plat_path_free(file);
    gui_env_free(&env);
    plat_run_tick();

    CHECK(first_file);
    CHECK(second_open);
    CHECK(all_closed);
    CHECK(comic_dir);
    CHECK_INT(first_count, 1);
    CHECK_INT(second_count, 1);
    CHECK(installed);
}

// Dropped bookmarks ask to confirm adding many games, then their executables
TEST(drop_bookmarks_exe_add) {
    gui_env_t env;
    gui_env_init(&env, exes_env_draw);
    env.app->settings->select_executable_after_add = true;
    game_t* existing = app_game_create(env.app, 1);
    plat_path_t* file = plat_path_dup(env.dir);
    plat_path_join(file, "bookmarks.html");
    static const char
        html[] = "<A HREF=\"https://f95zone.to/threads/1/\">A</A><A HREF=\"threads/b.2/\">B</A>"
                 "<A HREF=\"threads/c.3/\">C</A>";
    plat_path_write_raw(file, html, sizeof(html) - 1);

    gui_ui_drop(&env.gui, plat_path_cstr(file));
    for(int32_t i = 0; i < 1000 && app_import_list_empty_p(env.app->imports); i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    gui_ui_games_imports(&env.gui);
    gui_env_frames(&env, 2);
    const size_t asked = gui_popup_ptr_list_size(env.gui.ui_state.popups);
    gui_popup_t* popup = *gui_popup_ptr_list_back(env.gui.ui_state.popups);
    const bool confirm = strstr(m_string_get_cstr(popup->label), "Are you sure?") != NULL;
    const bool not_added = game_ptr_dict_size(env.app->games) == 1;
    const gui_popup_button_t* yes = gui_popup_button_array_get(popup->buttons, 0);
    yes->func(&env.gui, yes->ctx);
    picker_env_wait(&env);
    const size_t games = game_ptr_dict_size(env.app->games);
    const bool picker = env.gui.ui_state.file_picker != NULL;
    // Pressed directly, the confirmation stays open behind the summary and the picker
    const size_t popups = gui_popup_ptr_list_size(env.gui.ui_state.popups);
    bool duplicate = false;
    for each(gui_popup_t**, shown, gui_popup_ptr_list_t, env.gui.ui_state.popups) {
        duplicate |= strstr(m_string_get_cstr((*shown)->label), "Duplicate games") != NULL;
    }

    plat_path_free(file);
    UNUSED(existing);
    gui_env_free(&env);
    CHECK_INT(asked, 1);
    CHECK(confirm);
    CHECK(not_added);
    CHECK_INT(games, 3);
    CHECK(picker);
    CHECK_INT(popups, 3);
    CHECK(duplicate);
}

#if PLAT_OS != PLAT_OS_WINDOWS
// File not found asks for another one, which replaces it and gets launched
TEST(game_exe_missing_replace) {
    gui_env_t env;
    gui_env_init(&env, exes_env_draw);
    game_t* game = app_game_create(env.app, 1);
    m_string_set_cstr(*m_string_list_push_back_new(game->executables), "/gone/game.sh");
    plat_path_t* marker = plat_path_dup(env.dir);
    plat_path_join(marker, "launched");
    plat_path_t* file = plat_path_dup(env.dir);
    plat_path_join(file, "game.sh");
    m_string_t script;
    m_string_init_printf(script, "#!/bin/sh\ntouch '%s'\n", plat_path_cstr(marker));
    plat_path_write_raw(file, m_string_get_cstr(script), m_string_size(script));
    m_string_clear(script);

    gui_ui_game_launch(&env.gui, game, NULL);
    bool asked = false;
    for(int32_t i = 0; i < 1000 && !asked; i++) {
        plat_run_tick();
        gui_ui_game_exes_missing(&env.gui);
        asked = !gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);
        plat_time_sleep_ms(1);
    }
    gui_env_frames(&env, 2);
    gui_popup_t* popup = *gui_popup_ptr_list_back(env.gui.ui_state.popups);
    const bool not_found = strstr(m_string_get_cstr(popup->label), "File not found") != NULL;
    const gui_popup_button_t* yes = gui_popup_button_array_get(popup->buttons, 0);
    yes->func(&env.gui, yes->ctx);
    picker_env_wait(&env);
    gui_ui_file_picker_drop(&env.gui, plat_path_cstr(file));
    gui_env_frames(&env, 2);
    bool launched = false;
    for(int32_t i = 0; i < 2000 && !launched; i++) {
        plat_run_tick();
        launched = plat_path_is_file(marker);
        plat_time_sleep_ms(1);
    }
    const size_t count = m_string_list_size(game->executables);
    const bool replaced = count == 1 && m_string_equal_cstr_p(
                                            *m_string_list_front(game->executables),
                                            plat_path_cstr(file));
    plat_path_free(marker);
    plat_path_free(file);
    gui_env_free(&env);
    plat_run_tick();

    CHECK(asked);
    CHECK(not_found);
    CHECK(replaced);
    CHECK(launched);
}
#endif
