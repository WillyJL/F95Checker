#define TEST_SUITE "tab_bar"
#include "gui_env.h"

typedef struct {
    gui_env_t env;
    tab_ptr tab;
    // Of the last item, the close button
    ImVec2 close_center;
} tab_env_t;

static void tab_menu_draw(gui_env_t* env) {
    tab_env_t* t = env->ctx;
    if(tab_list_empty_p(env->app->tabs)) return;
    gui_ui_tab_context_menu(&env->gui, t->tab);
    const ImVec2 min = ImGui_GetItemRectMin();
    const ImVec2 max = ImGui_GetItemRectMax();
    t->close_center = (ImVec2){(min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f};
}

static void tab_env_init(tab_env_t* t) {
    gui_env_init(&t->env, tab_menu_draw);
    t->env.ctx = t;
    t->tab = app_tab_create(t->env.app);
    t->env.app->settings->display_tab = t->tab;
}

static void tab_click_close(tab_env_t* t) {
    ImGuiIO_AddMousePosEvent(t->env.gui.io, t->close_center.x, t->close_center.y);
    gui_env_frame(&t->env);
    ImGuiIO_AddMouseButtonEvent(t->env.gui.io, ImGuiMouseButton_Left, true);
    gui_env_frame(&t->env);
    ImGuiIO_AddMouseButtonEvent(t->env.gui.io, ImGuiMouseButton_Left, false);
    gui_env_frame(&t->env);
}

// The name is focused when the menu opens, so typing renames right away
TEST(rename) {
    tab_env_t t;
    tab_env_init(&t);
    gui_env_frames(&t.env, 2);
    ImGuiIO_AddInputCharactersUTF8(t.env.gui.io, "Mine");
    gui_env_frames(&t.env, 2);
    const bool renamed = m_string_equal_cstr_p(t.tab->name, "Mine");
    gui_env_free(&t.env);
    CHECK(renamed);
}

TEST(close) {
    tab_env_t t;
    tab_env_init(&t);
    t.env.app->settings->confirm_on_remove = false;
    gui_env_frames(&t.env, 2);
    tab_click_close(&t);
    // Closed after the frame, the tabs could be being drawn
    const bool kept_during_frame = !tab_list_empty_p(t.env.app->tabs);
    plat_run_tick();
    const bool closed = tab_list_empty_p(t.env.app->tabs);
    const bool display_reset = t.env.app->settings->display_tab == NULL;
    gui_env_free(&t.env);
    CHECK(kept_during_frame);
    CHECK(closed);
    CHECK(display_reset);
}

TEST(close_confirm) {
    tab_env_t t;
    tab_env_init(&t);
    t.env.app->settings->confirm_on_remove = true;
    gui_env_frames(&t.env, 2);
    tab_click_close(&t);
    plat_run_tick();
    const bool kept = !tab_list_empty_p(t.env.app->tabs);
    const size_t popups = gui_popup_ptr_list_size(t.env.gui.ui_state.popups);
    gui_env_free(&t.env);
    CHECK(kept);
    CHECK_INT(popups, 1);
}

static void tab_bar_draw(gui_env_t* env) {
    gui_ui_tab_bar(&env->gui);
    gui_ui_games_list(&env->gui);
}

// Games can move to a tab made in the same frame, before the index knows about it
TEST(new_tab_with_games) {
    gui_env_t env;
    gui_env_init(&env, tab_bar_draw);
    game_t* game = app_game_create(env.app, 1);
    gui_env_frames(&env, 2);
    tab_ptr tab = app_tab_create(env.app);
    app_games_move_to_tab(env.app, &game, 1, tab);
    env.app->settings->display_tab = tab;
    gui_env_frames(&env, 3);
    const bool shown = env.gui.ui_state.current_tab == tab;
    gui_env_free(&env);
    CHECK(shown);
}

// Closing the last tab hides the tab bar, which then can't switch away from it
TEST(close_shown_tab) {
    gui_env_t env;
    gui_env_init(&env, tab_bar_draw);
    tab_ptr tab = app_tab_create(env.app);
    game_t* game = app_game_create(env.app, 1);
    app_games_move_to_tab(env.app, &game, 1, tab);
    env.app->settings->display_tab = tab;
    gui_env_frames(&env, 3);
    const bool shown = env.gui.ui_state.current_tab == tab;
    app_tab_delete(env.app, tab);
    gui_env_frames(&env, 3);
    const bool back = env.gui.ui_state.current_tab == NULL;
    gui_env_free(&env);
    CHECK(shown);
    CHECK(back);
}
