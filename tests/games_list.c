#define TEST_SUITE "games_list"
#include "test.h"

#include "gui/ui/_ui.h"
#include "gui/ui/components/_games_list.h"
#include "gui/ui/ui.h"

#include <dcimgui/dcimgui_internal.h>

TEST(versions_format) {
    game_t* game = game_init();
    m_string_set(game->version, "3");
    m_string_set(game->installed, "2");
    m_string_set(game->finished, "1");
    m_string_t out;
    m_string_init(out);

    // Older finished and installed versions go before the latest
    gui_ui_game_versions_format(game, true, true, true, out);
    CHECK_MSTR(out, mdi_flag_checkered " 1  |  " mdi_download " 2  |  " mdi_star_shooting " 3");
    gui_ui_game_versions_format(game, true, false, false, out);
    CHECK_MSTR(out, mdi_star_shooting " 3");
    gui_ui_game_versions_format(game, false, true, true, out);
    CHECK_MSTR(out, mdi_flag_checkered " 1  |  " mdi_download " 2");
    gui_ui_game_versions_format(game, false, false, false, out);
    CHECK_MSTR(out, "");

    // Finished what is installed, so only one of them
    m_string_set(game->finished, "2");
    gui_ui_game_versions_format(game, true, true, true, out);
    CHECK_MSTR(out, mdi_download " 2  |  " mdi_star_shooting " 3");
    gui_ui_game_versions_format(game, false, true, true, out);
    CHECK_MSTR(out, mdi_flag_checkered " 2");
    gui_ui_game_versions_format(game, false, false, true, out);
    CHECK_MSTR(out, mdi_download " 2");

    // Up to date shows only the latest
    m_string_set(game->installed, "3");
    m_string_set(game->finished, "3");
    gui_ui_game_versions_format(game, true, true, true, out);
    CHECK_MSTR(out, mdi_star_shooting " 3");

    m_string_clear(out);
    game_free(game);
}

typedef struct {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
} list_env_t;

static void list_env_init(list_env_t* env) {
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
}

static void list_env_free(list_env_t* env) {
    ImVector_ImTextureDataPtr* textures = &ImGui_GetPlatformIO()->Textures;
    for(int32_t i = 0; i < textures->Size; i++) {
        ImTextureData_SetStatus(textures->Data[i], ImTextureStatus_Destroyed);
    }
    gui_ui_free(&env->gui);
    ImGui_DestroyContext(NULL);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

static void list_env_frame(list_env_t* env) {
    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env->gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    gui_ui_games_list(&env->gui);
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

TEST(row_click_selects) {
    list_env_t env;
    list_env_init(&env);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 3; i++) {
        list_env_frame(&env);
    }

    // Header row, then the first game, clicked in the middle of the name
    const ImGuiStyle* style = env.gui.style;
    const float32_t header_height = ImGui_GetTextLineHeight() + style->CellPadding.y * 2;
    const float32_t row_height = ImGui_GetFrameHeight() + style->CellPadding.y * 2;
    const float32_t y = style->WindowPadding.y + header_height + row_height * 1.5f;
    ImGuiIO_AddMousePosEvent(env.gui.io, 640.0f, y);
    list_env_frame(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, true);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
    list_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, false);
    list_env_frame(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, false);
    list_env_frame(&env);

    // Sorted by name, so the second row is game 2
    const size_t count = game_selection_count(&env.gui.ui_state.selection);
    const bool second = game_selection_contains(&env.gui.ui_state.selection, 2);

    // Removed games are deselected
    app_game_delete(env.app, *game_ptr_dict_get(env.app->games, 2));
    list_env_frame(&env);
    const size_t count_after_delete = game_selection_count(&env.gui.ui_state.selection);

    list_env_free(&env);
    CHECK_INT(count, 1);
    CHECK(second);
    CHECK_INT(count_after_delete, 0);
}

static void list_env_right_click(list_env_t* env, size_t row) {
    const ImGuiStyle* style = env->gui.style;
    const float32_t header_height = ImGui_GetTextLineHeight() + style->CellPadding.y * 2;
    const float32_t row_height = ImGui_GetFrameHeight() + style->CellPadding.y * 2;
    const float32_t y = style->WindowPadding.y + header_height + row_height * (row + 0.5f);
    ImGuiIO_AddMousePosEvent(env->gui.io, 640.0f, y);
    list_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 1, true);
    list_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 1, false);
    for(int32_t i = 0; i < 3; i++) {
        list_env_frame(env);
    }
}

TEST(row_context_menu) {
    list_env_t env;
    list_env_init(&env);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 3; i++) {
        list_env_frame(&env);
    }

    list_env_right_click(&env, 0);
    const bool single = ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_Escape, true);
    list_env_frame(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_Escape, false);
    list_env_frame(&env);
    const bool closed = !ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);

    game_selection_set(&env.gui.ui_state.selection, 1, true);
    game_selection_set(&env.gui.ui_state.selection, 3, true);
    list_env_right_click(&env, 2);
    const bool multi = ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);

    list_env_free(&env);
    CHECK(single);
    CHECK(closed);
    CHECK(multi);
}

// Whether some draw list ends with this color, so it's drawn over everything before it
static bool list_env_drawn_last(ImU32 color) {
    const ImDrawData* draw_data = ImGui_GetDrawData();
    for(int32_t i = 0; i < draw_data->CmdLists.Size; i++) {
        const ImVector_ImDrawVert* vtx = &draw_data->CmdLists.Data[i]->VtxBuffer;
        if(vtx->Size > 0 && vtx->Data[vtx->Size - 1].col == color) return true;
    }
    return false;
}

TEST(selection_over_widgets) {
    list_env_t env;
    list_env_init(&env);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    game_selection_set(&env.gui.ui_state.selection, 2, true);
    for(int32_t i = 0; i < 3; i++) {
        list_env_frame(&env);
    }

    const ImColor4 accent = env.gui.style->Colors[ImGuiCol_ButtonHovered];
    const ImU32 color = ImGui_GetColorU32ImVec4(
        gui_ui_color_alpha(&env.gui, accent, accent.w * 0.5f));
    const bool drawn_last = list_env_drawn_last(color);

    list_env_free(&env);
    CHECK(drawn_last);
}

// Middle of the first enabled column in a row, using the only table there is
static ImVec2 list_env_cell(list_env_t* env, games_list_column_t col, size_t row) {
    const ImGuiTable* table = &ImGui_GetCurrentContext()->Tables.Buf.Data[0];
    const ImGuiTableColumn* column = &table->Columns.Data[col];
    const ImGuiStyle* style = env->gui.style;
    const float32_t header_height = ImGui_GetTextLineHeight() + style->CellPadding.y * 2;
    const float32_t row_height = ImGui_GetFrameHeight() + style->CellPadding.y * 2;
    return (ImVec2){
        column->WorkMinX + ImGui_GetFrameHeight() / 2,
        style->WindowPadding.y + header_height + row_height * (row + 0.5f),
    };
}

static void list_env_click(list_env_t* env, ImVec2 pos) {
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    list_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    list_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    list_env_frame(env);
    list_env_frame(env);
}

TEST(selecting_takes_row_clicks) {
    list_env_t env;
    list_env_init(&env);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 3; i++) {
        list_env_frame(&env);
    }
    game_t* game = *game_ptr_dict_get(env.app->games, 1);
    const ImVec2 checkbox = list_env_cell(&env, GAMES_LIST_COLUMN_FINISHED_CHECKBOX, 0);

    // Nothing selected, the checkbox gets the click and the hover color stays under it
    list_env_click(&env, checkbox);
    const bool finished = !m_string_empty_p(game->finished);
    const size_t highlights = gui_row_highlight_array_size(env.gui.ui_state.row_highlights);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, true);
    list_env_click(&env, checkbox);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, false);
    list_env_frame(&env);
    const bool unfinished = m_string_empty_p(game->finished);
    const size_t ctrl_selected = game_selection_count(&env.gui.ui_state.selection);

    // Selected games, the row takes the click to deselect, with its highlights over the widgets
    game_selection_set(&env.gui.ui_state.selection, 3, true);
    ImGuiIO_AddMousePosEvent(env.gui.io, checkbox.x, checkbox.y);
    list_env_frame(&env);
    list_env_frame(&env);
    const size_t selecting_highlights = gui_row_highlight_array_size(
        env.gui.ui_state.row_highlights);
    list_env_click(&env, checkbox);
    const bool still_unfinished = m_string_empty_p(game->finished);
    const size_t selected = game_selection_count(&env.gui.ui_state.selection);

    list_env_free(&env);
    CHECK(finished);
    CHECK_INT(highlights, 0);
    CHECK(unfinished);
    CHECK_INT(ctrl_selected, 0);
    CHECK_INT(selecting_highlights, 2);
    CHECK(still_unfinished);
    CHECK_INT(selected, 0);
}

TEST(selecting_keeps_columns) {
    list_env_t env;
    list_env_init(&env);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 4; i++) {
        list_env_frame(&env);
    }
    const ImGuiTable* table = &ImGui_GetCurrentContext()->Tables.Buf.Data[0];
    float32_t min_x[_GAMES_LIST_COLUMN_MAX];
    float32_t max_x[_GAMES_LIST_COLUMN_MAX];
    for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
        min_x[col] = table->Columns.Data[col].MinX;
        max_x[col] = table->Columns.Data[col].MaxX;
    }

    game_selection_set(&env.gui.ui_state.selection, 1, true);
    for(int32_t i = 0; i < 4; i++) {
        list_env_frame(&env);
    }
    int32_t moved = 0;
    for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
        if(table->Columns.Data[col].MinX != min_x[col] ||
           table->Columns.Data[col].MaxX != max_x[col]) {
            moved++;
        }
    }

    list_env_free(&env);
    CHECK_INT(moved, 0);
}
