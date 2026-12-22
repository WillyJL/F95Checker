#define TEST_SUITE "games_grid"
#include "gui_env.h"

#include "gui/ui/components/_games_list.h"

#include <dcimgui/dcimgui_internal.h>

TEST(grid_columns) {
    float32_t width;
    CHECK_INT(gui_ui_games_grid_columns(1000.0f, 10.0f, 3, 200.0f, &width), 3);
    CHECK_FLOAT(width, (1000.0f - 60.0f) / 3);
    CHECK_INT(gui_ui_games_grid_columns(1000.0f, 10.0f, 6, 200.0f, &width), 4);
    CHECK_FLOAT(width, 230.0f);

    // Exactly the minimum width still fits
    CHECK_INT(gui_ui_games_grid_columns(880.0f, 10.0f, 4, 200.0f, &width), 4);
    CHECK_FLOAT(width, 200.0f);
    CHECK_INT(gui_ui_games_grid_columns(880.0f, 10.0f, 4, 210.0f, &width), 3);

    // Always one, even when too narrow or asked for none
    CHECK_INT(gui_ui_games_grid_columns(1000.0f, 10.0f, 3, 2000.0f, &width), 1);
    CHECK_FLOAT(width, 980.0f);
    CHECK_INT(gui_ui_games_grid_columns(1000.0f, 10.0f, 0, 200.0f, &width), 1);
    CHECK_INT(gui_ui_games_grid_columns(1000.0f, 10.0f, INT32_MAX, 200.0f, &width), 4);
}

TEST(kanban_cells_per_column) {
    // 44 for the padding and scrollbars of 2 columns, 416 for each cell in both
    CHECK_INT(gui_ui_games_kanban_cells_per_column(1000.0f, 4.0f, 200.0f, 8.0f, 14.0f, 2), 2);
    CHECK_INT(gui_ui_games_kanban_cells_per_column(1292.0f, 4.0f, 200.0f, 8.0f, 14.0f, 2), 2);
    CHECK_INT(gui_ui_games_kanban_cells_per_column(1293.0f, 4.0f, 200.0f, 8.0f, 14.0f, 2), 3);
    CHECK_INT(gui_ui_games_kanban_cells_per_column(100.0f, 4.0f, 200.0f, 8.0f, 14.0f, 2), 1);
    CHECK_INT(gui_ui_games_kanban_cells_per_column(1000.0f, 4.0f, 0.0f, 0.0f, 14.0f, 2), 1);
}

static void views_env_draw(gui_env_t* env) {
    switch(env->app->settings->display_mode) {
    default:
    case DISPLAY_MODE_LIST:
        gui_ui_games_list(&env->gui);
        break;
    case DISPLAY_MODE_GRID:
        gui_ui_games_grid(&env->gui);
        break;
    case DISPLAY_MODE_KANBAN:
        gui_ui_games_kanban(&env->gui);
        break;
    }
}

static void views_env_init(gui_env_t* env, display_mode_t mode, game_id_t count) {
    gui_env_init(env, views_env_draw);
    env->app->settings->display_mode = mode;
    for(game_id_t id = 1; id <= count; id++) {
        game_t* game = app_game_create(env->app, id);
        m_string_printf(game->name, "Game %d", id);
        m_string_set(game->version, "1.0");
    }
    gui_env_frames(env, 3);
}

// The table of the view, not the one only used for the list's columns
static ImGuiTable* views_env_table(void) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    ImGuiTable* found = NULL;
    for(int32_t i = 0; i < ctx->Tables.Buf.Size; i++) {
        ImGuiTable* table = &ctx->Tables.Buf.Data[i];
        if(table->LastFrameActive != ctx->FrameCount) continue;
        if(table->ColumnsCount != _GAMES_LIST_COLUMN_MAX || found == NULL) {
            found = table;
        }
    }
    return found;
}

static void views_env_click(gui_env_t* env, ImVec2 pos, bool ctrl) {
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    gui_env_frame(env);
    if(ctrl) {
        ImGuiIO_AddKeyEvent(env->gui.io, ImGuiKey_LeftCtrl, true);
    }
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    gui_env_frame(env);
    if(ctrl) {
        ImGuiIO_AddKeyEvent(env->gui.io, ImGuiKey_LeftCtrl, false);
    }
    gui_env_frame(env);
    plat_run_tick();
    gui_env_frame(env);
}

// Top left corner of the first cell, where the remove button goes
static ImVec2 views_env_first_cell(gui_env_t* env) {
    const ImGuiTable* table = views_env_table();
    return (ImVec2){
        table->Columns.Data[0].WorkMinX,
        table->InnerWindow->Pos.y + gui_ui_size(&env->gui, 8.0f),
    };
}

TEST(cell_clicks) {
    gui_env_t env;
    views_env_init(&env, DISPLAY_MODE_GRID, 3);
    env.app->settings->show_remove_btn = true;
    env.app->settings->confirm_on_remove = false;
    gui_env_frames(&env, 2);
    const ImGuiStyle* style = env.gui.style;
    const ImVec2 cell = views_env_first_cell(&env);
    const ImVec2 image = {cell.x + 100.0f, cell.y + 40.0f};
    const ImVec2 remove = {
        cell.x + style->ItemSpacing.x + 4.0f,
        cell.y + style->ItemSpacing.y + 4.0f,
    };

    // Sorted by name, so the first cell is game 1
    views_env_click(&env, image, true);
    const size_t selected = game_selection_count(&env.gui.ui_state.selection);
    const bool first = game_selection_contains(&env.gui.ui_state.selection, 1);

    // While selecting, the cell takes the click over its widgets to deselect
    views_env_click(&env, remove, false);
    const size_t deselected = game_selection_count(&env.gui.ui_state.selection);
    const bool kept = game_ptr_dict_get(env.app->games, 1) != NULL;

    // Otherwise the widgets get it
    views_env_click(&env, remove, false);
    const bool removed = game_ptr_dict_get(env.app->games, 1) == NULL;

    // And the cell opens the info popup
    views_env_click(&env, image, false);
    const bool info = !gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);

    gui_env_free(&env);
    CHECK_INT(selected, 1);
    CHECK(first);
    CHECK_INT(deselected, 0);
    CHECK(kept);
    CHECK(removed);
    CHECK(info);
}

// Moves the mouse all over the window, returning an id hovered by more than one item
static ImGuiID views_env_sweep(gui_env_t* env, int32_t* hovered) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(float32_t y = 0.0f; y < env->gui.io->DisplaySize.y; y += 12.0f) {
        for(float32_t x = 0.0f; x < env->gui.io->DisplaySize.x; x += 24.0f) {
            ImGuiIO_AddMousePosEvent(env->gui.io, x, y);
            gui_env_frame(env);
            *hovered += ctx->HoveredIdPreviousFrame != 0;
            if(ctx->HoveredIdPreviousFrameItemCount > 1) return ctx->HoveredIdPreviousFrame;
        }
    }
    return 0;
}

static void views_env_sweep_mode(display_mode_t mode) {
    gui_env_t env;
    views_env_init(&env, mode, 4);
    env.app->settings->show_remove_btn = true;
    label_ptr label = app_label_create(env.app);
    m_string_set(label->name, "Some Label");
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, env.app->games) {
        game_t* game = pair->value;
        if(game->id % 2 == 0) {
            // Same text in the type and version pills
            game->type = GAME_TYPE_UNCHECKED;
            m_string_set(game->version, "Unchecked");
            continue;
        }
        app_game_label_add(env.app, game, label);
        game->archived = true;
        game->updated = true;
        game->unknown_tags_flag = true;
        game->status = GAME_STATUS_ON_HOLD;
        m_string_set(game->notes, "Notes");
        m_string_set(game->developer, "Developer");
        m_string_set(game->installed, "0.9");
        m_string_set(game->finished, "0.8");
        m_string_set(game->version, "A version long enough to be cut in half by the cell");
    }
    gui_env_frame(&env);

    // Every column on, so the cells have every widget
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(int32_t i = 0; i < ctx->Tables.Buf.Size; i++) {
        ImGuiTable* table = &ctx->Tables.Buf.Data[i];
        if(table->ColumnsCount != _GAMES_LIST_COLUMN_MAX) continue;
        for(int32_t col = 0; col < table->ColumnsCount; col++) {
            table->Columns.Data[col].IsUserEnabledNextFrame = true;
        }
    }
    gui_env_frames(&env, 3);
    size_t enabled = 0;
    for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
        enabled += env.gui.ui_state.columns_enabled[col];
    }

    int32_t hovered = 0;
    const ImGuiID conflict = views_env_sweep(&env, &hovered);
    gui_env_free(&env);
    CHECK_INT(enabled, _GAMES_LIST_COLUMN_MAX);
    CHECK(hovered > 100);
    CHECK_INT(conflict, 0);
}

TEST(list_no_id_conflicts) {
    views_env_sweep_mode(DISPLAY_MODE_LIST);
}

TEST(grid_no_id_conflicts) {
    views_env_sweep_mode(DISPLAY_MODE_GRID);
}

TEST(kanban_no_id_conflicts) {
    views_env_sweep_mode(DISPLAY_MODE_KANBAN);
}

static float32_t views_env_scroll_percent(void) {
    const ImGuiWindow* window = views_env_table()->InnerWindow;
    return window->Scroll.y / window->ScrollMax.y;
}

TEST(sync_scroll) {
    gui_env_t env;
    views_env_init(&env, DISPLAY_MODE_LIST, 60);
    ImGuiWindow* list = views_env_table()->InnerWindow;
    ImGui_SetScrollYImGuiWindowPtr(list, list->ScrollMax.y / 2);
    gui_env_frames(&env, 2);
    const float32_t list_percent = views_env_scroll_percent();

    env.app->settings->display_mode = DISPLAY_MODE_GRID;
    env.gui.ui_state.switched_display_mode = true;
    gui_env_frames(&env, 4);
    const float32_t grid_percent = views_env_scroll_percent();
    const bool switched = env.gui.ui_state.switched_display_mode;

    // Back to a list that only drew its header in the meantime
    env.app->settings->display_mode = DISPLAY_MODE_LIST;
    env.gui.ui_state.switched_display_mode = true;
    gui_env_frames(&env, 4);
    const float32_t back_percent = views_env_scroll_percent();

    gui_env_free(&env);
    CHECK(fabsf(list_percent - 0.5f) < 0.01f);
    CHECK(fabsf(grid_percent - 0.5f) < 0.01f);
    CHECK(!switched);
    CHECK(fabsf(back_percent - 0.5f) < 0.01f);
}

// Whether the selection is drawn over the cell's widgets and image, from its top
static void views_env_selection_over(display_mode_t mode) {
    gui_env_t env;
    views_env_init(&env, mode, 1);
    game_selection_set(&env.gui.ui_state.selection, 1, true);
    gui_env_frames(&env, 3);

    // Kanban cells are in child windows, so look in the one with the selection. In draw order,
    // vertices stay in the order they were added when channels reorder what is drawn.
    const ImU32 selected = gui_ui_game_selected_color(&env.gui);
    const ImU32 image = ImGui_GetColorU32(ImGuiCol_FrameBg);
    int32_t last_image = -1;
    int32_t first_selected = -1;
    float32_t image_top = FLT_MAX;
    float32_t selected_top = FLT_MAX;
    const ImVector_ImGuiWindowPtr* windows = &ImGui_GetCurrentContext()->Windows;
    for(int32_t w = 0; w < windows->Size && first_selected < 0; w++) {
        const ImDrawList* draw_list = windows->Data[w]->DrawList;
        last_image = -1;
        image_top = FLT_MAX;
        int32_t n = 0;
        for(int32_t c = 0; c < draw_list->CmdBuffer.Size; c++) {
            const ImDrawCmd* cmd = &draw_list->CmdBuffer.Data[c];
            for(uint32_t i = cmd->IdxOffset; i < cmd->IdxOffset + cmd->ElemCount; i++, n++) {
                const ImDrawVert* vert = &draw_list->VtxBuffer
                                              .Data[draw_list->IdxBuffer.Data[i] + cmd->VtxOffset];
                if(vert->col == image) {
                    last_image = n;
                    image_top = MIN(image_top, vert->pos.y);
                } else if(vert->col == selected) {
                    if(first_selected < 0) first_selected = n;
                    selected_top = MIN(selected_top, vert->pos.y);
                }
            }
        }
    }
    gui_env_free(&env);
    CHECK(last_image >= 0);
    CHECK(first_selected > last_image);
    CHECK(selected_top <= image_top);
}

TEST(grid_selection_over_widgets) {
    views_env_selection_over(DISPLAY_MODE_GRID);
}

TEST(kanban_selection_over_widgets) {
    views_env_selection_over(DISPLAY_MODE_KANBAN);
}
