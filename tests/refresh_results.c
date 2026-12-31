#define TEST_SUITE "refresh_results"
#include "gui_env.h"

#include <dcimgui/dcimgui_internal.h>

static void results_env_draw(gui_env_t* env) {
    gui_ui_refresh_results(&env->gui);
    gui_ui_popups(&env->gui);
}

static void results_env_init(gui_env_t* env) {
    gui_env_init(env, results_env_draw);
    const game_type_t types[] = {GAME_TYPE_GIF, GAME_TYPE_RENPY, GAME_TYPE_UNITY};
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env->app, id);
        m_string_printf(game->name, "Game %d", 4 - id);
        m_string_set_cstr(game->version, "2.0");
        game->type = types[id - 1];
        game->status = GAME_STATUS_NORMAL;
    }
}

static void results_env_update(gui_env_t* env, game_id_t id) {
    app_update_t* update = app_updates_safe_get(env->app->refresh.updates, id);
    m_string_printf((*update)->name, "Old %d", id);
    m_string_set_cstr((*update)->version, "1.0");
    (*update)->status = GAME_STATUS_ON_HOLD;
}

// Clicks the last of the buttons at the bottom right
static void results_env_click_last_button(gui_env_t* env) {
    const ImGuiWindow* window = ImGui_GetTopMostPopupModal();
    const ImGuiStyle* style = env->gui.style;
    const ImVec2 pos = {
        window->Pos.x + window->Size.x - style->WindowPadding.x - 5.0f,
        window->Pos.y + window->Size.y - style->WindowPadding.y - 5.0f,
    };
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    gui_env_frames(env, 4);
}

TEST(updates) {
    gui_env_t env;
    results_env_init(&env);
    results_env_update(&env, 1);
    results_env_update(&env, 2);
    results_env_update(&env, 3);
    env.app->refresh.results_generation++;
    env.app->refresh.updates_generation++;
    gui_env_frames(&env, 4);

    // Games first, by name, then the media
    const bool opened = gui_ui_popup_is_open(&env.gui, "updates");
    game_ptr_array_t sorted;
    game_ptr_array_init(sorted);
    gui_ui_updates_sorted(&env.gui, sorted);
    char order[16];
    snprintf(
        order,
        sizeof(order),
        "%d,%d,%d",
        (*game_ptr_array_get(sorted, 0))->id,
        (*game_ptr_array_get(sorted, 1))->id,
        (*game_ptr_array_get(sorted, 2))->id);
    game_ptr_array_clear(sorted);
    const bool titled = strstr(ImGui_GetTopMostPopupModal()->Name, "3 updates") != NULL;

    // Replaced by the next refresh, keeping the updates
    env.app->refresh.results_generation++;
    env.app->refresh.updates_generation++;
    gui_env_frames(&env, 4);
    const bool reopened = gui_ui_popup_is_open(&env.gui, "updates");
    const size_t kept = app_updates_size(env.app->refresh.updates);

    // Seen by the user
    results_env_click_last_button(&env);
    const bool closed = !gui_ui_popup_is_open(&env.gui, "updates");
    const size_t cleared = app_updates_size(env.app->refresh.updates);

    gui_env_free(&env);
    CHECK(opened);
    CHECK_STR(order, "3,2,1");
    CHECK(titled);
    CHECK(reopened);
    CHECK_INT(kept, 3);
    CHECK(closed);
    CHECK_INT(cleared, 0);
}

TEST(errors_and_missing_threads) {
    gui_env_t env;
    results_env_init(&env);
    m_string_t error;
    m_string_init_set(error, "SOME_ERROR");
    game_id_set_push(*app_api_errors_safe_get(env.app->refresh.api_errors, error), 1);
    m_string_clear(error);
    game_id_set_push(env.app->refresh.missing_threads, 2);
    game_id_set_push(env.app->refresh.missing_threads, 3);
    env.app->refresh.results_generation++;
    gui_env_frames(&env, 4);
    const bool api_errors = gui_ui_popup_is_open(&env.gui, "api_errors");
    const bool missing = gui_ui_popup_is_open(&env.gui, "missing_threads");
    const bool no_updates = !gui_ui_popup_is_open(&env.gui, "updates");

    // Missing threads is on top, its last button archives them
    results_env_click_last_button(&env);
    const bool archived = (*game_ptr_dict_get(env.app->games, 2))->archived &&
                          (*game_ptr_dict_get(env.app->games, 3))->archived &&
                          !(*game_ptr_dict_get(env.app->games, 1))->archived;

    // A refresh without errors closes the rest
    app_api_errors_reset(env.app->refresh.api_errors);
    game_id_set_reset(env.app->refresh.missing_threads);
    env.app->refresh.results_generation++;
    gui_env_frames(&env, 4);
    const size_t popups = gui_popup_ptr_list_size(env.gui.ui_state.popups);

    gui_env_free(&env);
    CHECK(api_errors);
    CHECK(missing);
    CHECK(no_updates);
    CHECK(archived);
    CHECK_INT(popups, 0);
}

TEST(updates_of_failed_refresh) {
    gui_env_t env;
    results_env_init(&env);
    game_id_set_push(env.app->refresh.missing_threads, 2);
    env.app->refresh.results_generation++;
    gui_env_frames(&env, 4);

    // Only the updates, the earlier popups stay
    results_env_update(&env, 1);
    env.app->refresh.updates_generation++;
    gui_env_frames(&env, 4);
    const bool updates = gui_ui_popup_is_open(&env.gui, "updates");
    const bool missing = gui_ui_popup_is_open(&env.gui, "missing_threads");

    gui_env_free(&env);
    CHECK(updates);
    CHECK(missing);
}
