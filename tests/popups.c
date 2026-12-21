#define TEST_SUITE "popups"
#include "test.h"

#include "gui/ui/_ui.h"
#include "gui/ui/ui.h"

#include <dcimgui/dcimgui_internal.h>

// ImGui without a window or renderer, enough to run the popups with fake input
typedef struct {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
} popups_env_t;

typedef struct {
    int32_t drawn;
    int32_t freed;
    int32_t clicked;
    bool close;
    const char* close_id;
    ImVec2 pos;
    ImVec2 size;
} popup_state_t;

static void popups_env_init(popups_env_t* env) {
    env->dir = test_temp_dir_init();
    env->app = app_init(env->dir);
    env->gui = (gui_t){.app = env->app};
    ImGui_CreateContext(NULL);
    env->gui.io = ImGui_GetIO();
    env->gui.style = ImGui_GetStyle();
    env->gui.io->IniFilename = NULL;
    env->gui.io->DisplaySize = (ImVec2){1280.0f, 720.0f};
    env->gui.io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    env->gui.fonts.base = env->gui.fonts.mono = ImFontAtlas_AddFontDefaultBitmap(
        env->gui.io->Fonts,
        NULL);
    gui_ui_init(&env->gui);
}

static void popups_env_free(popups_env_t* env) {
    gui_ui_free(&env->gui);
    ImGui_DestroyContext(NULL);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

static void popups_env_frame(popups_env_t* env) {
    env->gui.io->DeltaTime = 1.0f / 60.0f;
    ImGui_NewFrame();
    ImGui_Begin("main", NULL, ImGuiWindowFlags_None);
    gui_ui_popups(&env->gui);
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

// Popups need a couple of frames to settle their size and position
static void popups_env_frames(popups_env_t* env) {
    for(int32_t i = 0; i < 4; i++) {
        popups_env_frame(env);
    }
}

static void popups_env_click(popups_env_t* env, float32_t x, float32_t y) {
    ImGuiIO_AddMousePosEvent(env->gui.io, x, y);
    popups_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    popups_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    popups_env_frames(env);
}

static bool popup_content(gui_t* gui, void* ctx) {
    popup_state_t* state = ctx;
    state->drawn++;
    state->pos = ImGui_GetWindowPos();
    state->size = ImGui_GetWindowSize();
    if(state->close_id != NULL) {
        gui_ui_popup_close(gui, state->close_id);
    }
    ImGui_Dummy((ImVec2){200.0f, 100.0f});
    return state->close;
}

static void popup_ctx_free(void* ctx) {
    popup_state_t* state = ctx;
    state->freed++;
}

static void popup_clicked(gui_t* gui, void* ctx) {
    UNUSED(gui);
    popup_state_t* state = ctx;
    state->clicked++;
}

static gui_popup_params_t popup_params(const char* id, popup_state_t* state) {
    return (gui_popup_params_t){
        .title = "Test",
        .id = id,
        .content = popup_content,
        .ctx = state,
        .ctx_free = popup_ctx_free,
    };
}

TEST(content_closes) {
    popups_env_t env;
    popups_env_init(&env);
    popup_state_t state = {};
    gui_popup_params_t params = popup_params("a", &state);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    CHECK_INT(state.drawn, 4);
    CHECK(gui_ui_popup_is_open(&env.gui, "a"));
    CHECK_INT(state.freed, 0);

    state.close = true;
    popups_env_frames(&env);
    CHECK_INT(state.drawn, 5);
    CHECK_INT(state.freed, 1);
    CHECK(!gui_ui_popup_is_open(&env.gui, "a"));
    popups_env_free(&env);
    CHECK_INT(state.freed, 1);
}

TEST(same_id_replaces) {
    popups_env_t env;
    popups_env_init(&env);
    popup_state_t first = {};
    popup_state_t second = {};
    gui_popup_params_t params = popup_params("a", &first);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    params = popup_params("a", &second);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    CHECK_INT(first.drawn, 4);
    CHECK_INT(first.freed, 1);
    CHECK_INT(second.drawn, 4);
    CHECK_INT(second.freed, 0);
    popups_env_free(&env);
    CHECK_INT(second.freed, 1);
}

TEST(stacking) {
    popups_env_t env;
    popups_env_init(&env);
    popup_state_t bottom = {};
    popup_state_t top = {};
    gui_popup_params_t params = popup_params("bottom", &bottom);
    gui_ui_popup_push(&env.gui, &params);
    params = popup_params("top", &top);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    CHECK_INT(bottom.drawn, 4);
    CHECK_INT(top.drawn, 4);

    // The one on top must survive the one below it closing
    top.close_id = "bottom";
    popups_env_frames(&env);
    CHECK_INT(bottom.freed, 1);
    CHECK_INT(top.freed, 0);
    CHECK_INT(top.drawn, 8);
    CHECK(gui_ui_popup_is_open(&env.gui, "top"));
    popups_env_free(&env);
}

// Dear ImGui 1.93.0 failed an assert when dimming the background
TEST(fractional_display_scale) {
    popups_env_t env;
    popups_env_init(&env);
    env.gui.io->DisplayFramebufferScale = (ImVec2){1.25f, 1.25f};
    popup_state_t state = {};
    const gui_popup_params_t params = popup_params(NULL, &state);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    CHECK(state.drawn > 0);
    popups_env_free(&env);
}

TEST(weak_closes_outside) {
    popups_env_t env;
    popups_env_init(&env);
    popup_state_t weak = {};
    popup_state_t strong = {};
    gui_popup_params_t params = popup_params("weak", &weak);
    params.weak = true;
    gui_ui_popup_push(&env.gui, &params);
    params = popup_params("strong", &strong);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);

    // Not on top, and the one on top isn't weak
    popups_env_click(&env, 5.0f, 5.0f);
    CHECK(gui_ui_popup_is_open(&env.gui, "weak"));
    CHECK(gui_ui_popup_is_open(&env.gui, "strong"));

    gui_ui_popup_close(&env.gui, "strong");
    popups_env_frames(&env);
    popups_env_click(&env, 640.0f, 360.0f);
    CHECK(gui_ui_popup_is_open(&env.gui, "weak"));
    popups_env_click(&env, 5.0f, 5.0f);
    CHECK(!gui_ui_popup_is_open(&env.gui, "weak"));
    popups_env_free(&env);
}

TEST(weak_survives_click_that_opened_it) {
    popups_env_t env;
    popups_env_init(&env);
    popup_state_t state = {};
    ImGuiIO_AddMousePosEvent(env.gui.io, 5.0f, 5.0f);
    popups_env_frame(&env);
    gui_popup_params_t params = popup_params("weak", &state);
    params.weak = true;
    gui_ui_popup_push(&env.gui, &params);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
    popups_env_frame(&env);
    CHECK(gui_ui_popup_is_open(&env.gui, "weak"));
    popups_env_free(&env);
}

TEST(weak_survives_click_that_opened_it_scaled) {
    const float32_t scales[] = {0.5f, 4.0f};
    for(size_t i = 0; i < ARRAY_LEN(scales); i++) {
        popups_env_t env;
        popups_env_init(&env);
        env.app->settings->interface_scaling = scales[i];
        gui_ui_apply_styles(&env.gui);
        popup_state_t state = {};
        ImGuiIO_AddMousePosEvent(env.gui.io, 5.0f, 5.0f);
        popups_env_frame(&env);
        gui_popup_params_t params = popup_params("weak", &state);
        params.weak = true;
        gui_ui_popup_push(&env.gui, &params);
        ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
        popups_env_frame(&env);
        CHECK(gui_ui_popup_is_open(&env.gui, "weak"));
        popups_env_free(&env);
    }
}

TEST(button) {
    popups_env_t env;
    popups_env_init(&env);
    popup_state_t state = {};
    const gui_popup_button_t buttons[] = {
        {.text = "Cancel"},
        {.text = "Confirm", .func = popup_clicked, .ctx = &state},
    };
    gui_popup_params_t params = popup_params("a", &state);
    params.buttons = buttons;
    params.buttons_count = ARRAY_LEN(buttons);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);

    // Last button is in the bottom right corner
    popups_env_click(
        &env,
        state.pos.x + state.size.x - env.gui.style->WindowPadding.x - 5.0f,
        state.pos.y + state.size.y - env.gui.style->WindowPadding.y - 5.0f);
    CHECK_INT(state.clicked, 1);
    CHECK_INT(state.freed, 1);
    CHECK(!gui_ui_popup_is_open(&env.gui, "a"));
    popups_env_free(&env);
}

TEST(msgbox) {
    popups_env_t env;
    popups_env_init(&env);
    popup_state_t state = {};
    msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_ERROR, "Error", "100% %s broken");
    m_string_set(msgbox->more, "Details");
    gui_ui_msgbox_push(&env.gui, msgbox, NULL, 0, &state, popup_ctx_free);
    popups_env_frames(&env);
    popups_env_click(&env, 5.0f, 5.0f);
    CHECK_INT(gui_popup_ptr_list_size(env.gui.ui_state.popups), 1);
    CHECK_INT(state.freed, 0);
    popups_env_free(&env);
    CHECK_INT(state.freed, 1);
}

TEST(msgbox_keeps_size) {
    popups_env_t env;
    popups_env_init(&env);
    msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_ERROR, "Error", "Something went wrong");
    m_string_set(msgbox->more, "Some details that are quite a bit longer than the message");
    gui_ui_msgbox_push(&env.gui, msgbox, NULL, 0, NULL, NULL);
    popups_env_frames(&env);
    const ImGuiWindow* window = ImGui_GetCurrentContext()->OpenPopupStack.Data[0].Window;
    const ImVec2 closed = window->Size;
    popups_env_frames(&env);
    CHECK_FLOAT(window->Size.x, closed.x);
    CHECK_FLOAT(window->Size.y, closed.y);

    // The whole row toggles more info, not only its text
    const float32_t row_x = window->Pos.x + closed.x - 2.0f * env.gui.style->WindowPadding.x;
    const float32_t row_y = window->Pos.y + closed.y / 2.0f;
    ImVec2 open = closed;
    for(float32_t y = row_y - 30.0f; y < row_y + 30.0f && open.y <= closed.y; y += 5.0f) {
        popups_env_click(&env, row_x, y);
        open = window->Size;
    }
    CHECK(open.x > closed.x);
    CHECK(open.y > closed.y);
    popups_env_frames(&env);
    CHECK_FLOAT(window->Size.x, open.x);
    CHECK_FLOAT(window->Size.y, open.y);
    popups_env_free(&env);
}

// Buttons are right aligned, so the one before the last is left of it
static void popups_env_click_second_last_button(popups_env_t* env, const char* last_text) {
    const ImGuiWindow* window = ImGui_GetTopMostPopupModal();
    const ImGuiStyle* style = env->gui.style;
    const float32_t last_width = ImGui_CalcTextSize(last_text).x + style->FramePadding.x * 2;
    popups_env_click(
        env,
        window->Pos.x + window->Size.x - style->WindowPadding.x - last_width -
            style->ItemSpacing.x - 5.0f,
        window->Pos.y + window->Size.y - style->WindowPadding.y - 5.0f);
}

TEST(games_remove_without_confirm) {
    popups_env_t env;
    popups_env_init(&env);
    env.app->settings->confirm_on_remove = false;
    game_t* game = app_game_create(env.app, 1);

    // Removed only after the frame, the caller is probably still drawing it
    gui_ui_games_remove(&env.gui, &game, 1);
    CHECK_INT(gui_popup_ptr_list_size(env.gui.ui_state.popups), 0);
    CHECK(game_ptr_dict_get(env.app->games, 1) != NULL);
    plat_run_tick();
    CHECK(game_ptr_dict_get(env.app->games, 1) == NULL);

    popups_env_free(&env);
}

TEST(games_remove_confirm) {
    popups_env_t env;
    popups_env_init(&env);
    env.app->settings->confirm_on_remove = true;
    game_t* games[] = {app_game_create(env.app, 1), app_game_create(env.app, 2)};

    // No keeps them
    gui_ui_games_remove(&env.gui, games, 1);
    popups_env_frames(&env);
    CHECK_INT(gui_popup_ptr_list_size(env.gui.ui_state.popups), 1);
    const ImGuiWindow* window = ImGui_GetTopMostPopupModal();
    popups_env_click(
        &env,
        window->Pos.x + window->Size.x - env.gui.style->WindowPadding.x - 5.0f,
        window->Pos.y + window->Size.y - env.gui.style->WindowPadding.y - 5.0f);
    plat_run_tick();
    popups_env_frames(&env);
    CHECK_INT(gui_popup_ptr_list_size(env.gui.ui_state.popups), 0);
    CHECK_INT(game_ptr_dict_size(env.app->games), 2);

    // Yes removes them, skipping one that is already gone
    gui_ui_games_remove(&env.gui, games, ARRAY_LEN(games));
    app_game_delete(env.app, games[0]);
    popups_env_frames(&env);
    popups_env_click_second_last_button(&env, mdi_cancel " No");
    CHECK_INT(game_ptr_dict_size(env.app->games), 1);
    plat_run_tick();
    CHECK_INT(game_ptr_dict_size(env.app->games), 0);
    popups_env_frames(&env);
    CHECK_INT(gui_popup_ptr_list_size(env.gui.ui_state.popups), 0);

    popups_env_free(&env);
}
