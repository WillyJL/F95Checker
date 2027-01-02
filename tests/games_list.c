#define TEST_SUITE "games_list"
#include "gui_env.h"

#include "gui/ini.h"
#include "gui/ui/components/_games_list.h"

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

static void list_env_draw(gui_env_t* env) {
    gui_ui_escape_closes_popup(&env->gui);
    gui_ui_games_list(&env->gui);
}

TEST(row_click_selects) {
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 3; i++) {
        gui_env_frame(&env);
    }

    // Header row, then the first game, clicked in the middle of the name
    const ImGuiStyle* style = env.gui.style;
    const float32_t header_height = ImGui_GetTextLineHeight() + style->CellPadding.y * 2;
    const float32_t row_height = ImGui_GetFrameHeight() + style->CellPadding.y * 2;
    const float32_t y = style->WindowPadding.y + header_height + row_height * 1.5f;
    ImGuiIO_AddMousePosEvent(env.gui.io, 640.0f, y);
    gui_env_frame(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, true);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, true);
    gui_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, 0, false);
    gui_env_frame(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_LeftCtrl, false);
    gui_env_frame(&env);

    // Sorted by name, so the second row is game 2
    const size_t count = game_selection_count(&env.gui.ui_state.selection);
    const bool second = game_selection_contains(&env.gui.ui_state.selection, 2);

    // Removed games are deselected
    app_game_delete(env.app, *game_ptr_dict_get(env.app->games, 2));
    gui_env_frame(&env);
    const size_t count_after_delete = game_selection_count(&env.gui.ui_state.selection);

    gui_env_free(&env);
    CHECK_INT(count, 1);
    CHECK(second);
    CHECK_INT(count_after_delete, 0);
}

static void list_env_right_click(gui_env_t* env, size_t row) {
    const ImGuiStyle* style = env->gui.style;
    const float32_t header_height = ImGui_GetTextLineHeight() + style->CellPadding.y * 2;
    const float32_t row_height = ImGui_GetFrameHeight() + style->CellPadding.y * 2;
    const float32_t y = style->WindowPadding.y + header_height + row_height * (row + 0.5f);
    ImGuiIO_AddMousePosEvent(env->gui.io, 640.0f, y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 1, true);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 1, false);
    for(int32_t i = 0; i < 3; i++) {
        gui_env_frame(env);
    }
}

TEST(row_context_menu) {
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 3; i++) {
        gui_env_frame(&env);
    }

    list_env_right_click(&env, 0);
    const bool single = ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_Escape, true);
    gui_env_frame(&env);
    ImGuiIO_AddKeyEvent(env.gui.io, ImGuiKey_Escape, false);
    gui_env_frame(&env);
    const bool closed = !ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);

    game_selection_set(&env.gui.ui_state.selection, 1, true);
    game_selection_set(&env.gui.ui_state.selection, 3, true);
    list_env_right_click(&env, 2);
    const bool multi = ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);

    gui_env_free(&env);
    CHECK(single);
    CHECK(closed);
    CHECK(multi);
}

// Play in the context menu is colored like the play button
TEST(context_menu_play_style) {
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    game_t* game = app_game_create(env.app, 1);
    m_string_set(game->name, "Game");
    m_string_list_push_back_new(game->executables);
    m_string_set_cstr(*m_string_list_back(game->executables), "missing.exe");
    game->executables_valid = false;
    for(int32_t i = 0; i < 3; i++) {
        gui_env_frame(&env);
    }

    list_env_right_click(&env, 0);
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    const bool open = ctx->OpenPopupStack.Size > 0;
    const ImU32 invalid = ImGui_GetColorU32ImVec4((ImVec4){0.87f, 0.20f, 0.20f, 1.0f});
    bool red = false;
    if(open) {
        const ImVector_ImDrawVert* vtx = &ctx->OpenPopupStack.Data[0].Window->DrawList->VtxBuffer;
        for(int32_t i = 0; i < vtx->Size; i++) {
            red = red || vtx->Data[i].col == invalid;
        }
    }

    gui_env_free(&env);
    CHECK(open);
    CHECK(red);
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
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    game_selection_set(&env.gui.ui_state.selection, 2, true);
    for(int32_t i = 0; i < 3; i++) {
        gui_env_frame(&env);
    }

    const ImColor4 accent = env.gui.style->Colors[ImGuiCol_ButtonHovered];
    const ImU32 color = ImGui_GetColorU32ImVec4(
        gui_ui_color_alpha(&env.gui, accent, accent.w * 0.5f));
    const bool drawn_last = list_env_drawn_last(color);

    gui_env_free(&env);
    CHECK(drawn_last);
}

// Middle of the first enabled column in a row, using the only table there is
static ImVec2 list_env_cell(gui_env_t* env, games_list_column_t col, size_t row) {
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

static void list_env_click(gui_env_t* env, ImVec2 pos) {
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    gui_env_frame(env);
    gui_env_frame(env);
}

TEST(selecting_takes_row_clicks) {
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 3; i++) {
        gui_env_frame(&env);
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
    gui_env_frame(&env);
    const bool unfinished = m_string_empty_p(game->finished);
    const size_t ctrl_selected = game_selection_count(&env.gui.ui_state.selection);

    // Selected games, the row takes the click to deselect, with its highlights over the widgets
    game_selection_set(&env.gui.ui_state.selection, 3, true);
    ImGuiIO_AddMousePosEvent(env.gui.io, checkbox.x, checkbox.y);
    gui_env_frame(&env);
    gui_env_frame(&env);
    const size_t selecting_highlights = gui_row_highlight_array_size(
        env.gui.ui_state.row_highlights);
    list_env_click(&env, checkbox);
    const bool still_unfinished = m_string_empty_p(game->finished);
    const size_t selected = game_selection_count(&env.gui.ui_state.selection);

    gui_env_free(&env);
    CHECK(finished);
    CHECK_INT(highlights, 0);
    CHECK(unfinished);
    CHECK_INT(ctrl_selected, 0);
    CHECK_INT(selecting_highlights, 2);
    CHECK(still_unfinished);
    CHECK_INT(selected, 0);
}

TEST(selecting_keeps_columns) {
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    for(game_id_t id = 1; id <= 3; id++) {
        game_t* game = app_game_create(env.app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    for(int32_t i = 0; i < 4; i++) {
        gui_env_frame(&env);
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
        gui_env_frame(&env);
    }
    int32_t moved = 0;
    for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
        if(table->Columns.Data[col].MinX != min_x[col] ||
           table->Columns.Data[col].MaxX != max_x[col]) {
            moved++;
        }
    }

    gui_env_free(&env);
    CHECK_INT(moved, 0);
}

TEST(column_name) {
    int32_t len;
    const char* name = games_list_column_name(GAMES_LIST_COLUMN_DEVELOPER, &len);
    CHECK_INT(len, (int32_t)strlen("Developer"));
    CHECK(strncmp(name, "Developer", strlen("Developer")) == 0);
    name = games_list_column_name(GAMES_LIST_COLUMN_SEPARATOR, &len);
    CHECK_INT(len, (int32_t)strlen("-----------------------------------"));
    CHECK(strncmp(name, "-----------------------------------", (size_t)len) == 0);
}

TEST(python_table_id) {
    // From an imgui.ini the Python version wrote
    CHECK_INT(gui_ini_python_main_frame_id("###game_list"), 0xF661F773);
}

TEST(python_column_ids) {
    // Every column of the Python version is still here, wherever it is in the order
    for(size_t i = 0; i < games_list_python_column_labels_count; i++) {
        const ImGuiID id = ImHashStr(games_list_python_column_labels[i]);
        int32_t found = 0;
        for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
            if(ImHashStr(games_list_column[col].label) == id) found++;
        }
        CHECK_INT(found, 1);
    }
    // A label with the old one after ### keeps the id
    CHECK_INT(
        ImHashStr("Renamed###" mdi_account " Developer"),
        ImHashStr(mdi_account " Developer"));
}

// Like the Python version writes it, with Developer shown before Name and sorted by Name
// descending
static void python_table_ini(m_string_t ini, ImGuiID id) {
    m_string_printf(ini, "[Table][0x%08X,%d]\nRefScale=20\n", id, _GAMES_LIST_COLUMN_MAX);
    for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
        const bool stretch = col == GAMES_LIST_COLUMN_NAME;
        const bool visible = col == GAMES_LIST_COLUMN_DEVELOPER ||
                             !(games_list_column[col].flags & ImGuiTableColumnFlags_DefaultHide);
        const int32_t order = col == GAMES_LIST_COLUMN_NAME      ? GAMES_LIST_COLUMN_DEVELOPER :
                              col == GAMES_LIST_COLUMN_DEVELOPER ? GAMES_LIST_COLUMN_NAME :
                                                                   (int32_t)col;
        m_string_cat_printf(
            ini,
            "Column %-2d %s Visible=%d Order=%d%s\n",
            col,
            stretch ? "Weight=1.0000" : "Width=-1",
            visible,
            order,
            col == GAMES_LIST_COLUMN_NAME ? " Sort=0^" : "");
    }
    m_string_cat_cstr(ini, "\n");
}

static void python_env_init(gui_env_t* env, const char* ini) {
    gui_env_init(env, list_env_draw);
    ImGui_LoadIniSettingsFromMemory(ini, 0);
    gui_env_frames(env, 3);
}

static const ImGuiTable* python_env_table(void) {
    return &ImGui_GetCurrentContext()->Tables.Buf.Data[0];
}

TEST(python_columns_imported) {
    m_string_t ini;
    m_string_init(ini);
    python_table_ini(ini, gui_ini_python_main_frame_id("###game_list"));
    gui_env_t env;
    python_env_init(&env, m_string_get_cstr(ini));

    const ImGuiTable* table = python_env_table();
    const ImGuiTableColumn* columns = table->Columns.Data;
    const bool developer_shown = env.gui.ui_state.columns_enabled[GAMES_LIST_COLUMN_DEVELOPER];
    const int32_t developer_order = columns[GAMES_LIST_COLUMN_DEVELOPER].DisplayOrder;
    const int32_t name_order = columns[GAMES_LIST_COLUMN_NAME].DisplayOrder;
    const int32_t name_sort = columns[GAMES_LIST_COLUMN_NAME].SortDirection;

    // Python's stays for it to keep using
    m_string_t python_header;
    m_string_init_printf(
        python_header,
        "[Table][0x%08X,%d]\n",
        gui_ini_python_main_frame_id("###game_list"),
        _GAMES_LIST_COLUMN_MAX);
    const bool python_kept = strstr(
                                 ImGui_SaveIniSettingsToMemory(NULL),
                                 m_string_get_cstr(python_header)) != NULL;

    gui_env_free(&env);
    m_string_clear(python_header);
    m_string_clear(ini);
    CHECK(developer_shown);
    CHECK_INT(developer_order, GAMES_LIST_COLUMN_NAME);
    CHECK_INT(name_order, GAMES_LIST_COLUMN_DEVELOPER);
    CHECK_INT(name_sort, ImGuiSortDirection_Descending);
    CHECK(python_kept);
}

TEST(python_columns_copied_with_ids) {
    m_string_t ini;
    m_string_init(ini);
    python_table_ini(ini, 0x1111);
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    ImGui_LoadIniSettingsFromMemory(m_string_get_cstr(ini), 0);

    const bool imported = games_list_import_python_settings(0x1111, 0x2222);
    const bool imported_again = games_list_import_python_settings(0x1111, 0x2222);
    const bool missing = games_list_import_python_settings(0x3333, 0x4444);
    // So they still match if the columns here move
    ImGuiTableSettings* settings = ImGui_TableSettingsFindByID(0x2222);
    int32_t ids_matching = 0;
    for(size_t i = 0; i < games_list_python_column_labels_count; i++) {
        const ImGuiTableColumnSettings* column = &ImGuiTableSettings_GetColumnSettings(
            settings)[i];
        if(column->ID == ImHashStr(games_list_python_column_labels[i])) ids_matching++;
    }
    const int32_t name_sort = ImGuiTableSettings_GetColumnSettings(
                                  settings)[GAMES_LIST_COLUMN_NAME]
                                  .SortDirection;

    gui_env_free(&env);
    m_string_clear(ini);
    CHECK(imported);
    CHECK(!imported_again);
    CHECK(!missing);
    CHECK_INT(ids_matching, (int32_t)games_list_python_column_labels_count);
    CHECK_INT(name_sort, ImGuiSortDirection_Descending);
}

TEST(python_columns_imported_independent_tab_views) {
    m_string_t ini;
    m_string_init(ini);
    python_table_ini(ini, gui_ini_python_main_frame_id("###game_list-1"));
    gui_env_t env;
    gui_env_init(&env, list_env_draw);
    env.app->settings->independent_tab_views = true;
    ImGui_LoadIniSettingsFromMemory(m_string_get_cstr(ini), 0);
    gui_env_frames(&env, 3);
    const bool developer_shown = env.gui.ui_state.columns_enabled[GAMES_LIST_COLUMN_DEVELOPER];
    gui_env_free(&env);
    m_string_clear(ini);
    CHECK(developer_shown);
}

TEST(python_columns_not_over_own) {
    // The id this table gets here
    gui_env_t env;
    python_env_init(&env, "");
    const ImGuiID id = python_env_table()->ID;
    gui_env_free(&env);

    m_string_t ini;
    m_string_init(ini);
    python_table_ini(ini, gui_ini_python_main_frame_id("###game_list"));
    m_string_cat_printf(ini, "[Table][0x%08X,%d]\n\n", id, _GAMES_LIST_COLUMN_MAX);
    python_env_init(&env, m_string_get_cstr(ini));
    const bool developer_shown = env.gui.ui_state.columns_enabled[GAMES_LIST_COLUMN_DEVELOPER];
    gui_env_free(&env);
    m_string_clear(ini);
    CHECK(!developer_shown);
}
