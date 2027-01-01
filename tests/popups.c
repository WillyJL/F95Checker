#define TEST_SUITE "popups"
#include "gui_env.h"

#include "gui/icons.h"

#include <dcimgui/dcimgui_internal.h>

typedef struct {
    int32_t drawn;
    int32_t freed;
    int32_t clicked;
    bool close;
    const char* close_id;
    ImVec2 pos;
    ImVec2 size;
} popup_state_t;

static void popups_env_draw(gui_env_t* env) {
    gui_ui_popups(&env->gui);
}

// Popups need a couple of frames to settle their size and position
static void popups_env_frames(gui_env_t* env) {
    for(int32_t i = 0; i < 4; i++) {
        gui_env_frame(env);
    }
}

static void popups_env_click(gui_env_t* env, float32_t x, float32_t y) {
    ImGuiIO_AddMousePosEvent(env->gui.io, x, y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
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
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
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
    gui_env_free(&env);
    CHECK_INT(state.freed, 1);
}

TEST(same_id_replaces) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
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
    gui_env_free(&env);
    CHECK_INT(second.freed, 1);
}

TEST(stacking) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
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
    gui_env_free(&env);
}

// Dear ImGui 1.93.0 failed an assert when dimming the background
TEST(fractional_display_scale) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    env.gui.io->DisplayFramebufferScale = (ImVec2){1.25f, 1.25f};
    popup_state_t state = {};
    const gui_popup_params_t params = popup_params(NULL, &state);
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    CHECK(state.drawn > 0);
    gui_env_free(&env);
}

TEST(weak_closes_outside) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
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
    gui_env_free(&env);
}

TEST(weak_survives_click_that_opened_it) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    popup_state_t state = {};
    ImGuiIO_AddMousePosEvent(env.gui.io, 5.0f, 5.0f);
    gui_env_frame(&env);
    gui_popup_params_t params = popup_params("weak", &state);
    params.weak = true;
    gui_ui_popup_push(&env.gui, &params);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
    gui_env_frame(&env);
    CHECK(gui_ui_popup_is_open(&env.gui, "weak"));
    gui_env_free(&env);
}

TEST(weak_survives_click_that_opened_it_scaled) {
    const float32_t scales[] = {0.5f, 4.0f};
    for(size_t i = 0; i < ARRAY_LEN(scales); i++) {
        gui_env_t env;
        gui_env_init(&env, popups_env_draw);
        env.app->settings->interface_scaling = scales[i];
        gui_ui_apply_styles(&env.gui);
        popup_state_t state = {};
        ImGuiIO_AddMousePosEvent(env.gui.io, 5.0f, 5.0f);
        gui_env_frame(&env);
        gui_popup_params_t params = popup_params("weak", &state);
        params.weak = true;
        gui_ui_popup_push(&env.gui, &params);
        ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
        gui_env_frame(&env);
        CHECK(gui_ui_popup_is_open(&env.gui, "weak"));
        gui_env_free(&env);
    }
}

TEST(button) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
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
    gui_env_free(&env);
}

// Choosing which executable to launch colors them like their play buttons, not for their folders
TEST(exe_choose_style) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    game_t* game = app_game_create(env.app, 1);
    m_string_set(game->name, "Game");
    for(int32_t i = 0; i < 2; i++) {
        m_string_list_push_back_new(game->executables);
        m_string_printf(*m_string_list_back(game->executables), "missing%d.exe", i);
    }
    const ImU32 invalid = ImGui_GetColorU32ImVec4((ImVec4){0.87f, 0.20f, 0.20f, 1.0f});
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    bool red[2] = {};
    for(int32_t folder = 0; folder < 2; folder++) {
        if(folder) {
            gui_ui_game_open_folder(&env.gui, game, NULL);
        } else {
            gui_ui_game_launch(&env.gui, game, NULL);
        }
        popups_env_frames(&env);
        if(ctx->OpenPopupStack.Size > 0) {
            const ImVector_ImDrawVert* vtx = &ctx->OpenPopupStack.Data[0]
                                                  .Window->DrawList->VtxBuffer;
            for(int32_t i = 0; i < vtx->Size; i++) {
                red[folder] = red[folder] || vtx->Data[i].col == invalid;
            }
        }
        gui_ui_popup_close(&env.gui, "game_exe_choose");
        popups_env_frames(&env);
    }
    const bool invalid_exes = !game->executables_valid;

    gui_env_free(&env);
    CHECK(invalid_exes);
    CHECK(red[0]);
    CHECK(!red[1]);
}

TEST(msgbox) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    popup_state_t state = {};
    msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_ERROR, "Error", "100% %s broken");
    m_string_set(msgbox->more, "Details");
    gui_ui_msgbox_push(&env.gui, msgbox, NULL, 0, &state, popup_ctx_free);
    popups_env_frames(&env);
    popups_env_click(&env, 5.0f, 5.0f);
    CHECK_INT(gui_popup_ptr_list_size(env.gui.ui_state.popups), 1);
    CHECK_INT(state.freed, 0);
    gui_env_free(&env);
    CHECK_INT(state.freed, 1);
}

TEST(msgbox_keeps_size) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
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
    gui_env_free(&env);
}

// Buttons are right aligned, so the one before the last is left of it
static void popups_env_click_second_last_button(gui_env_t* env, const char* last_text) {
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
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    env.app->settings->confirm_on_remove = false;
    game_t* game = app_game_create(env.app, 1);

    // Removed only after the frame, the caller is probably still drawing it
    gui_ui_games_remove(&env.gui, &game, 1);
    CHECK_INT(gui_popup_ptr_list_size(env.gui.ui_state.popups), 0);
    CHECK(game_ptr_dict_get(env.app->games, 1) != NULL);
    plat_run_tick();
    CHECK(game_ptr_dict_get(env.app->games, 1) == NULL);

    gui_env_free(&env);
}

TEST(games_remove_confirm) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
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

    gui_env_free(&env);
}

// Opens with an empty focused search, and escape closes it
TEST(tag_highlights) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    m_string_set(env.gui.ui_state.tag_search, "old");
    gui_ui_tag_highlights_open(&env.gui);
    gui_ui_tag_highlights_open(&env.gui);
    popups_env_frames(&env);
    const size_t opened = gui_popup_ptr_list_size(env.gui.ui_state.popups);
    ImGuiIO_AddInputCharactersUTF8(env.gui.io, "anal");
    popups_env_frames(&env);
    const bool typed = m_string_equal_cstr_p(env.gui.ui_state.tag_search, "anal");
    gui_env_key(&env, ImGuiKey_Escape);
    gui_env_key(&env, ImGuiKey_Escape);
    popups_env_frames(&env);
    const bool closed = !gui_ui_popup_is_open(&env.gui, "tag_highlights");
    gui_env_free(&env);
    CHECK_INT(opened, 1);
    CHECK(typed);
    CHECK(closed);
}

static ImGuiWindow* popups_about_window() {
    ImGuiWindow* popup = NULL;
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        if(strstr(ctx->Windows.Data[i]->Name, "###popup_about") != NULL) {
            popup = ctx->Windows.Data[i];
        }
    }
    return popup;
}

// Sized by the header once it's drawn, nothing after it like the names sticks out and makes it
// creep wider. Wider bullets show names that are placed as if they were narrower.
static bool popups_about_same_width(float32_t frame_padding) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    gui_icons_init(&env.gui);
    env.gui.style->FramePadding.x = frame_padding;
    gui_ui_about_open(&env.gui);
    gui_env_frames(&env, 2);
    ImGuiWindow* popup = popups_about_window();
    const float32_t first_width = popup != NULL ? popup->ContentSize.x : 0.0f;
    gui_env_frames(&env, 30);
    popup = popups_about_window();
    const bool same = popup != NULL && popup->ContentSize.x == first_width;
    gui_env_free(&env);
    gui_icons_free(&env.gui);
    return same;
}

TEST(about) {
    const bool same_width = popups_about_same_width(4.0f) && popups_about_same_width(16.0f);
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    gui_icons_init(&env.gui);
    gui_ui_about_open(&env.gui);
    popups_env_frames(&env);
    ImGuiWindow* popup = popups_about_window();
    const bool opened = gui_ui_popup_is_open(&env.gui, "about");

    // Text wraps inside the popup instead of growing it past the window
    const bool fits = popup != NULL && popup->Size.x <= env.gui.io->DisplaySize.x;

    // With the logo, which is any texture but the font atlas when headless
    SDL_GPUTexture* logo = gui_images_logo(&env.gui);
    bool drew_logo = false;
    ImVec2 logo_min = {FLT_MAX, FLT_MAX};
    ImVec2 logo_max = {-FLT_MAX, -FLT_MAX};
    for(int32_t i = 0; popup != NULL && i < popup->DrawList->CmdBuffer.Size; i++) {
        const ImDrawCmd* cmd = &popup->DrawList->CmdBuffer.Data[i];
        if(logo == NULL || cmd->ElemCount == 0 ||
           cmd->TexRef._TexID != (ImTextureID)(uintptr_t)logo) {
            continue;
        }
        drew_logo = true;
        for(uint32_t e = 0; e < cmd->ElemCount; e++) {
            const ImDrawIdx idx = popup->DrawList->IdxBuffer.Data[cmd->IdxOffset + e];
            const ImVec2 pos = popup->DrawList->VtxBuffer.Data[cmd->VtxOffset + idx].pos;
            logo_min = (ImVec2){MIN(logo_min.x, pos.x), MIN(logo_min.y, pos.y)};
            logo_max = (ImVec2){MAX(logo_max.x, pos.x), MAX(logo_max.y, pos.y)};
        }
    }
    // The text right of it, as tall as the logo and centered together with it
    ImVec2 text_min = {FLT_MAX, FLT_MAX};
    ImVec2 text_max = {-FLT_MAX, -FLT_MAX};
    for(int32_t i = 0; drew_logo && i < popup->DrawList->VtxBuffer.Size; i++) {
        const ImVec2 pos = popup->DrawList->VtxBuffer.Data[i].pos;
        if(pos.x > logo_max.x && pos.y >= logo_min.y - 1.0f && pos.y <= logo_max.y + 1.0f) {
            text_min = (ImVec2){MIN(text_min.x, pos.x), MIN(text_min.y, pos.y)};
            text_max = (ImVec2){MAX(text_max.x, pos.x), MAX(text_max.y, pos.y)};
        }
    }
    const float32_t line = ImGui_GetTextLineHeight();
    const bool text_as_tall = drew_logo && text_max.y > text_min.y &&
                              text_min.y - logo_min.y < line && logo_max.y - text_max.y < line;
    // The gap between them in the middle of the whole popup
    const float32_t gap = (logo_max.x + text_min.x) / 2.0f;
    const float32_t middle = popup != NULL ? popup->Pos.x + popup->Size.x / 2.0f : 0.0f;
    const bool scrollbar = popup != NULL && popup->ScrollbarY;
    const bool centered = drew_logo && fabsf(gap - middle) < 1.0f;

    gui_env_key(&env, ImGuiKey_Escape);
    popups_env_frames(&env);
    const bool closed = !gui_ui_popup_is_open(&env.gui, "about");
    gui_env_free(&env);
    gui_icons_free(&env.gui);
    CHECK(opened);
    CHECK(fits);
    CHECK(same_width);
    CHECK(drew_logo);
    CHECK(text_as_tall);
    CHECK(centered);
    // Where the middle of the whole popup and its content region differ
    CHECK(scrollbar);
    CHECK(closed);
}

static void popup_on_close(gui_t* gui, void* ctx) {
    UNUSED(gui);
    popup_state_t* state = ctx;
    state->clicked += 100;
}

TEST(on_close) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    popup_state_t replaced = {};
    popup_state_t closed_by_app = {};
    popup_state_t closed_by_user = {};

    gui_popup_params_t params = popup_params("a", &replaced);
    params.on_close = popup_on_close;
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    params = popup_params("a", &closed_by_app);
    params.on_close = popup_on_close;
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    gui_ui_popup_close(&env.gui, "a");
    popups_env_frames(&env);

    params = popup_params("b", &closed_by_user);
    params.on_close = popup_on_close;
    params.weak = true;
    gui_ui_popup_push(&env.gui, &params);
    popups_env_frames(&env);
    gui_env_key(&env, ImGuiKey_Escape);
    popups_env_frames(&env);

    gui_env_free(&env);
    CHECK_INT(replaced.clicked, 0);
    CHECK_INT(closed_by_app.clicked, 0);
    CHECK_INT(closed_by_user.clicked, 100);
    CHECK_INT(closed_by_user.freed, 1);
}

TEST(msgbox_id_replaces) {
    gui_env_t env;
    gui_env_init(&env, popups_env_draw);
    gui_ui_msgbox_push_id(
        &env.gui,
        "m",
        msgbox_init(MSGBOX_LEVEL_INFO, "A", "a"),
        NULL,
        0,
        NULL,
        NULL);
    gui_ui_msgbox_push_id(
        &env.gui,
        "m",
        msgbox_init(MSGBOX_LEVEL_INFO, "B", "b"),
        NULL,
        0,
        NULL,
        NULL);
    popups_env_frames(&env);
    const size_t count = gui_popup_ptr_list_size(env.gui.ui_state.popups);
    gui_env_free(&env);
    CHECK_INT(count, 1);
}
