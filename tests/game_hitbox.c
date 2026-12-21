#define TEST_SUITE "game_hitbox"
#include "test.h"

#include "gui/ui/_ui.h"
#include "gui/ui/components/_games_list.h"
#include "gui/ui/ui.h"

// A selectable per game, one under the other, like list rows without the table
typedef struct {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
    game_ptr_array_t shown;
    ImVec2 pos[3];
} hitbox_env_t;

static void hitbox_env_init(hitbox_env_t* env) {
    env->dir = test_temp_dir_init();
    env->app = app_init(env->dir);
    env->gui = (gui_t){.app = env->app};
    ImGui_CreateContext(NULL);
    env->gui.io = ImGui_GetIO();
    env->gui.style = ImGui_GetStyle();
    env->gui.io->IniFilename = NULL;
    env->gui.io->DisplaySize = (ImVec2){1280.0f, 720.0f};
    env->gui.io->DeltaTime = 1.0f / 60.0f;
    env->gui.io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    env->gui.fonts.base = env->gui.fonts.mono = ImFontAtlas_AddFontDefaultBitmap(
        env->gui.io->Fonts,
        NULL);
    gui_ui_init(&env->gui);
    game_ptr_array_init(env->shown);
    for(game_id_t id = 1; id <= (game_id_t)ARRAY_LEN(env->pos); id++) {
        game_t* game = app_game_create(env->app, id);
        game_ptr_array_push_back(env->shown, game);
        game_ptr_array_push_back(env->app->settings->manual_sort_list, game);
    }
}

static void hitbox_env_free(hitbox_env_t* env) {
    game_ptr_array_clear(env->shown);
    ImVector_ImTextureDataPtr* textures = &ImGui_GetPlatformIO()->Textures;
    for(int32_t i = 0; i < textures->Size; i++) {
        ImTextureData_SetStatus(textures->Data[i], ImTextureStatus_Destroyed);
    }
    gui_ui_free(&env->gui);
    ImGui_DestroyContext(NULL);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

static void hitbox_env_frame(hitbox_env_t* env) {
    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env->gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    for(size_t i = 0; i < game_ptr_array_size(env->shown); i++) {
        game_t* game = *game_ptr_array_get(env->shown, i);
        ImGui_PushIDInt(game->id);
        env->pos[i] = ImGui_GetCursorScreenPos();
        ImGui_SelectableEx("###hitbox", false, ImGuiSelectableFlags_None, (ImVec2){200.0f, 20.0f});
        gui_ui_game_hitbox_events(&env->gui, game, env->shown, true);
        ImGui_PopID();
    }
    ImGui_End();
    ImGui_EndFrame();

    // Like the list does on its next frame
    if(env->gui.ui_state.need_game_index_rebuild) {
        env->gui.ui_state.need_game_index_rebuild = false;
        game_ptr_array_set(env->shown, env->app->settings->manual_sort_list);
    }
}

static void hitbox_env_move(hitbox_env_t* env, size_t row) {
    ImGuiIO_AddMousePosEvent(env->gui.io, env->pos[row].x + 50.0f, env->pos[row].y + 10.0f);
    hitbox_env_frame(env);
}

static void hitbox_env_click(hitbox_env_t* env, size_t row, ImGuiKey key) {
    hitbox_env_move(env, row);
    if(key != ImGuiKey_None) {
        ImGuiIO_AddKeyEvent(env->gui.io, key, true);
    }
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    hitbox_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    hitbox_env_frame(env);
    if(key != ImGuiKey_None) {
        ImGuiIO_AddKeyEvent(env->gui.io, key, false);
        hitbox_env_frame(env);
    }
}

// Selected ids in id order, like "1,3"
static const char* hitbox_env_selected(hitbox_env_t* env) {
    static char buf[64];
    buf[0] = '\0';
    for(game_id_t id = 1; id <= (game_id_t)ARRAY_LEN(env->pos); id++) {
        if(!game_selection_contains(&env->gui.ui_state.selection, id)) continue;
        const size_t len = strlen(buf);
        snprintf(&buf[len], sizeof(buf) - len, "%s%d", len ? "," : "", id);
    }
    return buf;
}

// Game ids in manual sort order, like "3,1,2"
static const char* hitbox_env_manual_sort(hitbox_env_t* env) {
    static char buf[64];
    buf[0] = '\0';
    for each(game_ptr*, game, game_ptr_array_t, env->app->settings->manual_sort_list) {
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
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
    hitbox_env_frame(&env);
    hitbox_env_move(&env, 1);
    hitbox_env_move(&env, 2);
    CHECK_STR(hitbox_env_manual_sort(&env), "1,2,3");
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, false);
    hitbox_env_frame(&env);

    // Each game it passes over swaps with it, and the drag doesn't count as a click
    env.gui.ui_state.columns_enabled[GAMES_LIST_COLUMN_MANUAL_SORT] = true;
    hitbox_env_move(&env, 0);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
    hitbox_env_frame(&env);
    hitbox_env_move(&env, 1);
    hitbox_env_move(&env, 2);
    hitbox_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, false);
    hitbox_env_frame(&env);
    CHECK_STR(hitbox_env_manual_sort(&env), "2,3,1");
    CHECK_STR(hitbox_env_selected(&env), "");

    hitbox_env_free(&env);
}
