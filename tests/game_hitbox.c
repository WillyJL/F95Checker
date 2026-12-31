#define TEST_SUITE "game_hitbox"
#include "gui_env.h"

#include "gui/ui/components/_games_list.h"

// A selectable per game, one under the other, like list rows without the table
typedef struct {
    gui_env_t base;
    game_ptr_array_t shown;
    ImVec2 pos[3];
} hitbox_env_t;

static void hitbox_env_draw(gui_env_t* base) {
    hitbox_env_t* env = base->ctx;
    for(size_t i = 0; i < game_ptr_array_size(env->shown); i++) {
        game_t* game = *game_ptr_array_get(env->shown, i);
        ImGui_PushIDInt(game->id);
        env->pos[i] = ImGui_GetCursorScreenPos();
        ImGui_SelectableEx("###hitbox", false, ImGuiSelectableFlags_None, (ImVec2){200.0f, 20.0f});
        gui_ui_game_hitbox_events(&base->gui, game, env->shown, true);
        ImGui_PopID();
    }
}

static void hitbox_env_init(hitbox_env_t* env) {
    gui_env_init(&env->base, hitbox_env_draw);
    env->base.ctx = env;
    game_ptr_array_init(env->shown);
    for(game_id_t id = 1; id <= (game_id_t)ARRAY_LEN(env->pos); id++) {
        game_t* game = app_game_create(env->base.app, id);
        game_ptr_array_push_back(env->shown, game);
        game_ptr_array_push_back(env->base.app->settings->manual_sort_list, game);
    }
}

static void hitbox_env_free(hitbox_env_t* env) {
    game_ptr_array_clear(env->shown);
    gui_env_free(&env->base);
}

static void hitbox_env_frame(hitbox_env_t* env) {
    gui_env_frame(&env->base);

    // Like the list does on its next frame
    if(env->base.gui.ui_state.need_game_index_rebuild) {
        env->base.gui.ui_state.need_game_index_rebuild = false;
        game_ptr_array_set(env->shown, env->base.app->settings->manual_sort_list);
    }
}

static void hitbox_env_move(hitbox_env_t* env, size_t row) {
    ImGuiIO_AddMousePosEvent(env->base.gui.io, env->pos[row].x + 50.0f, env->pos[row].y + 10.0f);
    hitbox_env_frame(env);
}

static void hitbox_env_click(hitbox_env_t* env, size_t row, ImGuiKey key) {
    hitbox_env_move(env, row);
    if(key != ImGuiKey_None) {
        ImGuiIO_AddKeyEvent(env->base.gui.io, key, true);
    }
    ImGuiIO_AddMouseButtonEvent(env->base.gui.io, 0, true);
    hitbox_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->base.gui.io, 0, false);
    hitbox_env_frame(env);
    if(key != ImGuiKey_None) {
        ImGuiIO_AddKeyEvent(env->base.gui.io, key, false);
        hitbox_env_frame(env);
    }
}

// Selected ids in id order, like "1,3"
static const char* hitbox_env_selected(hitbox_env_t* env) {
    static char buf[64];
    buf[0] = '\0';
    for(game_id_t id = 1; id <= (game_id_t)ARRAY_LEN(env->pos); id++) {
        if(!game_selection_contains(&env->base.gui.ui_state.selection, id)) continue;
        const size_t len = strlen(buf);
        snprintf(&buf[len], sizeof(buf) - len, "%s%d", len ? "," : "", id);
    }
    return buf;
}

// Game ids in manual sort order, like "3,1,2"
static const char* hitbox_env_manual_sort(hitbox_env_t* env) {
    static char buf[64];
    buf[0] = '\0';
    for each(game_ptr*, game, game_ptr_array_t, env->base.app->settings->manual_sort_list) {
        const size_t len = strlen(buf);
        snprintf(&buf[len], sizeof(buf) - len, "%s%d", len ? "," : "", (*game)->id);
    }
    return buf;
}

TEST(select) {
    hitbox_env_t env;
    hitbox_env_init(&env);
    hitbox_env_frame(&env);

    hitbox_env_click(&env, 0, ImGuiKey_LeftCtrl);
    CHECK_STR(hitbox_env_selected(&env), "1");
    hitbox_env_click(&env, 0, ImGuiKey_LeftCtrl);
    CHECK_STR(hitbox_env_selected(&env), "");
    hitbox_env_click(&env, 0, ImGuiKey_LeftCtrl);
    hitbox_env_click(&env, 2, ImGuiKey_LeftShift);
    CHECK_STR(hitbox_env_selected(&env), "1,2,3");

    // Plain click deselects everything
    hitbox_env_click(&env, 1, ImGuiKey_None);
    CHECK_STR(hitbox_env_selected(&env), "");

    hitbox_env_free(&env);
}

TEST(manual_sort_drag) {
    hitbox_env_t env;
    hitbox_env_init(&env);
    hitbox_env_frame(&env);

    // Only swaps with manual sort enabled
    hitbox_env_move(&env, 0);
    ImGuiIO_AddMouseButtonEvent(env.base.gui.io, 0, true);
    hitbox_env_frame(&env);
    hitbox_env_move(&env, 1);
    hitbox_env_move(&env, 2);
    CHECK_STR(hitbox_env_manual_sort(&env), "1,2,3");
    ImGuiIO_AddMouseButtonEvent(env.base.gui.io, 0, false);
    hitbox_env_frame(&env);

    // Each game it passes over swaps with it, and the drag doesn't count as a click
    env.base.gui.ui_state.columns_enabled[GAMES_LIST_COLUMN_MANUAL_SORT] = true;
    hitbox_env_move(&env, 0);
    ImGuiIO_AddMouseButtonEvent(env.base.gui.io, 0, true);
    hitbox_env_frame(&env);
    hitbox_env_move(&env, 1);
    hitbox_env_move(&env, 2);
    hitbox_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.base.gui.io, 0, false);
    hitbox_env_frame(&env);
    CHECK_STR(hitbox_env_manual_sort(&env), "2,3,1");
    CHECK_STR(hitbox_env_selected(&env), "");

    hitbox_env_free(&env);
}
