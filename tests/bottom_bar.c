#define TEST_SUITE "bottom_bar"
#include "gui_env.h"

static void bar_env_draw(gui_env_t* env) {
    ImGui_BeginChild("list", (ImVec2){0.0f, -ImGui_GetFrameHeightWithSpacing()}, 0, 0);
    gui_ui_games_list(&env->gui);
    ImGui_EndChild();
    gui_ui_bottom_bar(&env->gui);
}

static void bar_env_init(gui_env_t* env) {
    gui_env_init(env, bar_env_draw);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env->app, id);
        m_string_printf(game->name, "Game %d", id);
    }
    gui_env_frames(env, 3);
}

TEST(typing_fills_box) {
    gui_env_t env;
    bar_env_init(&env);
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "ab");
    gui_env_frames(&env, 3);
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "c");
    gui_env_frames(&env, 3);
    m_string_t text;
    m_string_init_set(text, env.gui.ui_state.add_box_text);
    const bool active = ImGui_IsAnyItemActive();

    // Escape leaves the box and clears it
    gui_env_key(&env, ImGuiKey_Escape);
    const bool cleared = m_string_empty_p(env.gui.ui_state.add_box_text);
    const bool inactive = !ImGui_IsAnyItemActive();

    // Backspace without the box active removes the last character, not byte
    m_string_set(env.gui.ui_state.add_box_text, "a\xC3\xA9");
    gui_env_key(&env, ImGuiKey_Backspace);
    m_string_t backspaced;
    m_string_init_set(backspaced, env.gui.ui_state.add_box_text);

    gui_env_free(&env);
    CHECK_MSTR(text, "abc");
    CHECK(active);
    CHECK(cleared);
    CHECK(inactive);
    CHECK_MSTR(backspaced, "a");
    m_string_clear(text);
    m_string_clear(backspaced);
}

TEST(enter_adds_link) {
    gui_env_t env;
    bar_env_init(&env);
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "https://f95zone.to/threads/new-game.4/");
    gui_env_frames(&env, 3);
    const bool valid = env.gui.ui_state.add_box_valid;
    gui_env_key(&env, ImGuiKey_Enter);

    game_t** game = game_ptr_dict_get(env.app->games, 4);
    const bool added = game != NULL;
    m_string_t name;
    m_string_init_set(name, added ? m_string_get_cstr((*game)->name) : "");
    const bool emptied = m_string_empty_p(env.gui.ui_state.add_box_text) &&
                         !env.gui.ui_state.add_box_valid;

    gui_env_free(&env);
    CHECK(valid);
    CHECK(added);
    CHECK_MSTR(name, "new-game");
    CHECK(emptied);
    m_string_clear(name);
}

// Anything else searches F95zone like Python
TEST(enter_searches) {
    gui_env_t env;
    bar_env_init(&env);
    // Never the real F95zone
    env.app->f95zone_host = "http://127.0.0.1:1";
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "Some game's name");
    gui_env_frames(&env, 3);
    gui_env_key(&env, ImGuiKey_Enter);
    const bool opened = gui_ui_popup_is_open(&env.gui, "search");
    const bool emptied = m_string_empty_p(env.gui.ui_state.add_box_text);
    const bool searching = app_search_state(env.app) == APP_SEARCH_RUNNING;
    m_string_t query;
    m_string_init_set_cstr(query, app_search_query(env.app));
    gui_env_free(&env);
    CHECK(opened);
    CHECK(emptied);
    CHECK(searching);
    CHECK_MSTR(query, "Some game name");
    m_string_clear(query);
}

TEST(escape_resets_selection) {
    gui_env_t env;
    bar_env_init(&env);
    game_selection_set(&env.gui.ui_state.selection, 2, true);
    m_string_set(env.gui.ui_state.add_box_text, "game");
    gui_env_key(&env, ImGuiKey_Escape);
    const size_t count = game_selection_count(&env.gui.ui_state.selection);
    const bool cleared = m_string_empty_p(env.gui.ui_state.add_box_text);
    gui_env_free(&env);
    CHECK_INT(count, 0);
    CHECK(cleared);
}

TEST(ctrl_a_toggles_selection) {
    gui_env_t env;
    bar_env_init(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, true);
    gui_env_key(&env, ImGuiKey_A);
    const size_t all = game_selection_count(&env.gui.ui_state.selection);
    gui_env_key(&env, ImGuiKey_A);
    const size_t none = game_selection_count(&env.gui.ui_state.selection);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, false);
    gui_env_frame(&env);
    gui_env_free(&env);
    CHECK_INT(all, 3);
    CHECK_INT(none, 0);
}
