#define TEST_SUITE "bottom_bar"
#include "test.h"

#include "gui/ui/_ui.h"
#include "gui/ui/components/_components.h"
#include "gui/ui/ui.h"

typedef struct {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
} bar_env_t;

static void bar_env_frame(bar_env_t* env) {
    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env->gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    ImGui_BeginChild("list", (ImVec2){0.0f, -ImGui_GetFrameHeightWithSpacing()}, 0, 0);
    gui_ui_games_list(&env->gui);
    ImGui_EndChild();
    gui_ui_bottom_bar(&env->gui);
    ImGui_End();
    ImGui_Render();
    ImVector_ImTextureDataPtr* textures = ImGui_GetDrawData()->Textures;
    for(int32_t i = 0; textures != NULL && i < textures->Size; i++) {
        ImTextureData* texture = textures->Data[i];
        if(texture->Status == ImTextureStatus_WantDestroy) {
            ImTextureData_SetTexID(texture, 0);
            ImTextureData_SetStatus(texture, ImTextureStatus_Destroyed);
        } else if(texture->Status != ImTextureStatus_Destroyed) {
            ImTextureData_SetTexID(texture, 1);
            ImTextureData_SetStatus(texture, ImTextureStatus_OK);
        }
    }
}

static void bar_env_frames(bar_env_t* env, int32_t count) {
    for(int32_t i = 0; i < count; i++) {
        bar_env_frame(env);
    }
}

static void bar_env_init(bar_env_t* env) {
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
    gui_ui_apply_styles(&env->gui);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env->app, id);
        m_string_printf(game->name, "Game %d", id);
    }
    bar_env_frames(env, 3);
}

static void bar_env_free(bar_env_t* env) {
    ImVector_ImTextureDataPtr* textures = &ImGui_GetPlatformIO()->Textures;
    for(int32_t i = 0; i < textures->Size; i++) {
        ImTextureData_SetStatus(textures->Data[i], ImTextureStatus_Destroyed);
    }
    gui_ui_free(&env->gui);
    ImGui_DestroyContext(NULL);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

static void bar_env_key(bar_env_t* env, ImGuiKey key) {
    ImGuiIO_AddKeyEvent(env->gui.io, key, true);
    bar_env_frame(env);
    ImGuiIO_AddKeyEvent(env->gui.io, key, false);
    bar_env_frames(env, 2);
}

TEST(typing_fills_box) {
    bar_env_t env;
    bar_env_init(&env);
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "ab");
    bar_env_frames(&env, 3);
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "c");
    bar_env_frames(&env, 3);
    m_string_t text;
    m_string_init_set(text, env.gui.ui_state.add_box_text);
    const bool active = ImGui_IsAnyItemActive();

    // Escape leaves the box and clears it
    bar_env_key(&env, ImGuiKey_Escape);
    const bool cleared = m_string_empty_p(env.gui.ui_state.add_box_text);
    const bool inactive = !ImGui_IsAnyItemActive();

    // Backspace without the box active removes the last character, not byte
    m_string_set(env.gui.ui_state.add_box_text, "a\xC3\xA9");
    bar_env_key(&env, ImGuiKey_Backspace);
    m_string_t backspaced;
    m_string_init_set(backspaced, env.gui.ui_state.add_box_text);

    bar_env_free(&env);
    CHECK_MSTR(text, "abc");
    CHECK(active);
    CHECK(cleared);
    CHECK(inactive);
    CHECK_MSTR(backspaced, "a");
    m_string_clear(text);
    m_string_clear(backspaced);
}

TEST(enter_adds_link) {
    bar_env_t env;
    bar_env_init(&env);
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "https://f95zone.to/threads/new-game.4/");
    bar_env_frames(&env, 3);
    const bool valid = env.gui.ui_state.add_box_valid;
    bar_env_key(&env, ImGuiKey_Enter);

    game_t** game = game_ptr_dict_get(env.app->games, 4);
    const bool added = game != NULL;
    m_string_t name;
    m_string_init_set(name, added ? m_string_get_cstr((*game)->name) : "");
    const bool emptied = m_string_empty_p(env.gui.ui_state.add_box_text) &&
                         !env.gui.ui_state.add_box_valid;

    bar_env_free(&env);
    CHECK(valid);
    CHECK(added);
    CHECK_MSTR(name, "new-game");
    CHECK(emptied);
    m_string_clear(name);
}

TEST(escape_resets_selection) {
    bar_env_t env;
    bar_env_init(&env);
    game_selection_set(&env.gui.ui_state.selection, 2, true);
    m_string_set(env.gui.ui_state.add_box_text, "game");
    bar_env_key(&env, ImGuiKey_Escape);
    const size_t count = game_selection_count(&env.gui.ui_state.selection);
    const bool cleared = m_string_empty_p(env.gui.ui_state.add_box_text);
    bar_env_free(&env);
    CHECK_INT(count, 0);
    CHECK(cleared);
}

TEST(ctrl_a_toggles_selection) {
    bar_env_t env;
    bar_env_init(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, true);
    bar_env_key(&env, ImGuiKey_A);
    const size_t all = game_selection_count(&env.gui.ui_state.selection);
    bar_env_key(&env, ImGuiKey_A);
    const size_t none = game_selection_count(&env.gui.ui_state.selection);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, false);
    bar_env_frame(&env);
    bar_env_free(&env);
    CHECK_INT(all, 3);
    CHECK_INT(none, 0);
}
