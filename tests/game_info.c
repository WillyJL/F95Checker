#define TEST_SUITE "game_info"
#include "gui_env.h"

#include <dcimgui/dcimgui_internal.h>

static void game_info_draw(gui_env_t* env) {
    gui_ui_popups(&env->gui);
}

static game_t* game_info_game(gui_env_t* env, game_id_t id, const char* name) {
    game_t* game = app_game_create(env->app, id);
    m_string_set(game->name, name);
    return game;
}

static const char* game_info_title(gui_env_t* env) {
    if(gui_popup_ptr_list_empty_p(env->gui.ui_state.popups)) return "";
    return m_string_get_cstr((*gui_popup_ptr_list_front(env->gui.ui_state.popups))->label);
}

TEST(carousel) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_ptr_array_push_back(shown, game_info_game(&env, 1, "First"));
    game_ptr_array_push_back(shown, game_info_game(&env, 2, "Second"));
    game_ptr_array_push_back(shown, game_info_game(&env, 3, "Third"));

    gui_ui_game_info_open(&env.gui, *game_ptr_array_get(shown, 0), shown);
    gui_env_frames(&env, 3);
    const bool first = strncmp(game_info_title(&env), "First###", 8) == 0;
    gui_env_key(&env, ImGuiKey_RightArrow);
    const bool second = strncmp(game_info_title(&env), "Second###", 9) == 0;
    gui_env_key(&env, ImGuiKey_LeftArrow);
    gui_env_key(&env, ImGuiKey_LeftArrow);
    const bool wrapped = strncmp(game_info_title(&env), "Third###", 8) == 0;
    // Same popup the whole time
    const size_t popups = gui_popup_ptr_list_size(env.gui.ui_state.popups);

    // Closes once its game is gone
    app_game_delete(env.app, *game_ptr_array_get(shown, 2));
    gui_env_frames(&env, 2);
    const bool closed = gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(first);
    CHECK(second);
    CHECK(wrapped);
    CHECK_INT(popups, 1);
    CHECK(closed);
}

static ImVec2 game_info_window_size(gui_env_t* env) {
    ImGuiWindow* window = ImGui_FindWindowByName(game_info_title(env));
    return window != NULL ? window->Size : (ImVec2){0.0f, 0.0f};
}

// Same size for every game like Python, with or without a scrollbar, so the carousel doesn't
// shift things around
TEST(same_size) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_ptr_array_push_back(shown, game_info_game(&env, 1, "Short"));
    game_t* tall = game_info_game(&env, 2, "Tall");
    for(int32_t i = 0; i < 100; i++) {
        m_string_cat_cstr(tall->changelog, "Line\n");
    }
    game_ptr_array_push_back(shown, tall);

    gui_ui_game_info_open(&env.gui, *game_ptr_array_get(shown, 0), shown);
    gui_env_frames(&env, 3);
    const ImVec2 short_size = game_info_window_size(&env);
    gui_env_key(&env, ImGuiKey_RightArrow);
    gui_env_frames(&env, 2);
    const ImVec2 tall_size = game_info_window_size(&env);
    const float32_t expected = env.gui.io->DisplaySize.y * 0.9f;

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(short_size.y == expected);
    CHECK(tall_size.y == expected);
    CHECK(short_size.x > 0.0f);
    CHECK(short_size.x == tall_size.x);
}

// Every tab with all kinds of data, hovering everything finds no two items with the same id
static void game_info_sweep(bool custom) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    env.gui.io->DisplaySize = (ImVec2){1600.0f, 2400.0f};
    game_t* game = game_info_game(&env, 1, "Game");
    m_string_set(game->version, "1.0");
    m_string_set(game->changelog, "Changes");
    m_string_set(game->description, "About");
    m_string_set(game->notes, "Notes\nMore");
    m_string_list_push_back(game->executables, M_STRING_CTE("/a/game.sh"));
    m_string_list_push_back(game->executables, M_STRING_CTE("/b/game.sh"));
    m_bitset_set_at(game->tags, GAME_TAG_2DCG, true);
    m_bitset_set_at(game->tags, GAME_TAG_3DCG, true);
    m_string_list_push_back(game->unknown_tags, M_STRING_CTE("new"));
    app_game_label_add(env.app, game, app_label_create(env.app));
    app_game_label_add(env.app, game, app_label_create(env.app));
    for(int32_t i = 0; i < 2; i++) {
        game_download_t download;
        game_download_init(download);
        m_string_set(download->text, "Win");
        for(int32_t j = 0; j < 2; j++) {
            game_download_link_t link;
            game_download_link_init(link);
            m_string_set(link->label, "Mirror");
            m_string_set(link->url, "https://f95zone.to/x");
            game_download_link_list_push_back_move(download->links, &link);
        }
        game_download_list_push_back_move(game->downloads, &download);

        game_review_t review;
        game_review_init(review);
        m_string_set(review->user, "User");
        m_string_set(review->message, "Good");
        review->score = 4.0f;
        game_review_list_push_back_move(game->reviews, &review);
    }
    app_game_add_timeline_event(env.app, game, GAME_TIMELINE_EVENT_LAUNCHED, NULL);
    app_game_add_timeline_event(env.app, game, GAME_TIMELINE_EVENT_LAUNCHED, NULL);
    if(custom) {
        app_game_make_custom(env.app, game);
    }
    gui_ui_game_info_open(&env.gui, game, NULL);
    gui_env_frames(&env, 3);

    ImGuiContext* ctx = ImGui_GetCurrentContext();
    ImGuiTabBar* tab_bar = &ctx->TabBars.Buf.Data[0];
    const int32_t tabs = tab_bar->Tabs.Size;
    ImGuiID conflict = 0;
    int32_t selected = 0;
    int32_t hovered = 0;
    for(int32_t tab = 0; tab < tabs && conflict == 0; tab++) {
        const ImGuiID tab_id = tab_bar->Tabs.Data[tab].ID;
        tab_bar->NextSelectedTabId = tab_id;
        gui_env_frames(&env, 3);
        selected += tab_bar->SelectedTabId == tab_id;
        for(float32_t y = 0.0f; y < env.gui.io->DisplaySize.y && conflict == 0; y += 12.0f) {
            for(float32_t x = 0.0f; x < env.gui.io->DisplaySize.x && conflict == 0; x += 24.0f) {
                ImGuiIO_AddMousePosEvent(env.gui.io, x, y);
                gui_env_frame(&env);
                hovered += ctx->HoveredIdPreviousFrame != 0;
                if(ctx->HoveredIdPreviousFrameItemCount > 1) {
                    conflict = ctx->HoveredIdPreviousFrame;
                }
            }
        }
    }
    const bool open = !gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);
    gui_env_free(&env);
    // Custom games have no downloads and reviews
    CHECK_INT(tabs, custom ? 6 : 8);
    CHECK_INT(selected, tabs);
    CHECK(hovered > 100);
    CHECK(open);
    CHECK_INT(conflict, 0);
}

TEST(no_id_conflicts) {
    game_info_sweep(false);
}

TEST(no_id_conflicts_custom) {
    game_info_sweep(true);
}

// Right clicking the tab of the game opens the menu to move it to another one
TEST(tab_context_menu) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    game_t* game = game_info_game(&env, 1, "Game");
    tab_ptr tab = app_tab_create(env.app);
    const ImColor4 color = {1.0f, 0.0f, 1.0f, 1.0f};
    tab->color = color;
    app_games_move_to_tab(env.app, &game, 1, tab);
    gui_ui_game_info_open(&env.gui, game, NULL);
    gui_env_frames(&env, 3);

    // Found by its color, drawn only by the tab widget
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    const ImU32 col = ImGui_GetColorU32ImVec4(color);
    const ImVector_ImDrawVert* vtx = &ctx->OpenPopupStack.Data[0].Window->DrawList->VtxBuffer;
    ImVec2 min = {FLT_MAX, FLT_MAX};
    ImVec2 max = {-FLT_MAX, -FLT_MAX};
    for(int32_t i = 0; i < vtx->Size; i++) {
        if(vtx->Data[i].col != col) continue;
        min = (ImVec2){MIN(min.x, vtx->Data[i].pos.x), MIN(min.y, vtx->Data[i].pos.y)};
        max = (ImVec2){MAX(max.x, vtx->Data[i].pos.x), MAX(max.y, vtx->Data[i].pos.y)};
    }
    const bool found = min.x < max.x;
    ImGuiIO_AddMousePosEvent(env.gui.io, (min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f);
    gui_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, ImGuiMouseButton_Right, true);
    gui_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, ImGuiMouseButton_Right, false);
    gui_env_frames(&env, 2);
    const int32_t open = ctx->OpenPopupStack.Size;
    gui_env_free(&env);
    CHECK(found);
    CHECK_INT(open, 2);
}
