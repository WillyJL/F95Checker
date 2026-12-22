#include "../_ui.h"

#include "_games_list.h"

int32_t gui_ui_games_kanban_cells_per_column(
    float32_t avail,
    float32_t padding,
    float32_t cell_width,
    float32_t spacing,
    float32_t scrollbar,
    int32_t column_count) {
    const float32_t cell = (cell_width + spacing) * column_count;
    if(cell <= 0.0f) return 1;
    const float32_t base = (padding * 2 + scrollbar) * column_count;
    int32_t cells = 1;
    while(base + cell * cells < avail) {
        cells++;
    }
    return MAX(cells - 1, 1);
}

// Unlabelled games for a NULL label
static void gui_ui_games_kanban_column_games(
    game_ptr_array_ptr shown,
    label_ptr label,
    game_ptr_array_ptr out) {
    game_ptr_array_reset(out);
    for each(game_ptr*, game, game_ptr_array_t, shown) {
        const bool match = label == NULL ? label_ptr_list_empty_p((*game)->labels) :
                                           app_game_label_has(*game, label);
        if(match) {
            game_ptr_array_push_back(out, *game);
        }
    }
}

void gui_ui_games_kanban(gui_t* gui) {
    const settings_t* settings = gui->app->settings;
    const ImGuiStyle* style = gui->style;
    gui_ui_games_list_tick_columns(gui, settings->table_header_outside_list);

    gui_game_cell_config_t config;
    gui_ui_game_cell_config(gui, &config);
    const float32_t padding = gui_ui_size(gui, 4.0f);
    const float32_t cell_width = config.min_width;
    const float32_t image_height = cell_width / MIN(MAX(settings->cell_image_ratio, 0.5f), 5.0f);
    const size_t label_count = label_list_size(gui->app->labels);
    const int32_t column_count = (int32_t)label_count + 1;
    const int32_t cells_per_column = gui_ui_games_kanban_cells_per_column(
        ImGui_GetContentRegionAvail().x,
        padding,
        cell_width,
        style->ItemSpacing.x,
        style->ScrollbarSize,
        column_count);
    const float32_t table_width = (padding * 2 +
                                   (cell_width + style->ItemSpacing.x) * cells_per_column +
                                   style->ScrollbarSize) *
                                  column_count;

    ImGui_PushStyleVarImVec2(ImGuiStyleVar_CellPadding, (ImVec2){padding, padding});
    if(ImGui_BeginTableEx(
           "###game_kanban",
           column_count,
           ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX |
               ImGuiTableFlags_Reorderable | ImGuiTableFlags_NoHostExtendY |
               ImGuiTableFlags_SizingFixedSame | ImGuiTableFlags_BordersInnerV,
           (ImVec2){-style->ScrollbarSize, -ImGui_GetFrameHeightWithSpacing()},
           table_width)) {
        game_ptr_array_t empty;
        game_ptr_array_init(empty);
        game_ptr_array_t* shown = gui_ui_shown_games(gui);
        if(shown == NULL) {
            shown = &empty;
        }

        // Labels in order, then the unlabelled games
        label_ptr* columns = malloc(sizeof(label_ptr) * column_count);
        game_ptr_array_t* column_games = malloc(sizeof(game_ptr_array_t) * column_count);
        size_t col = 0;
        for each(label_t*, label, label_list_t, gui->app->labels) {
            columns[col++] = *label;
        }
        columns[col] = NULL;

        for(int32_t i = 0; i < column_count; i++) {
            ImGui_TableSetupColumn(
                columns[i] != NULL ? m_string_get_cstr(columns[i]->name) : "Not Labelled",
                ImGuiTableColumnFlags_WidthStretch);
        }

        m_string_t header;
        m_string_init(header);
        ImGui_TableSetupScrollFreeze(0, 1);
        ImGui_TableNextRowEx(ImGuiTableRowFlags_Headers, 0.0f);
        for(int32_t i = 0; i < column_count; i++) {
            game_ptr_array_init(column_games[i]);
            gui_ui_games_kanban_column_games(*shown, columns[i], column_games[i]);
            ImGui_TableSetColumnIndex(i);
            m_string_printf(
                header,
                "%s (%zu)###kanban_header_%d",
                columns[i] != NULL ? m_string_get_cstr(columns[i]->name) : "Not Labelled",
                game_ptr_array_size(column_games[i]),
                i);
            ImGui_TableHeader(m_string_get_cstr(header));
        }
        m_string_clear(header);

        for(int32_t i = 0; i < column_count; i++) {
            ImGui_TableNextColumn();
            ImGui_PushIDInt(i);
            ImGui_BeginChild(
                "###game_kanban_column",
                (ImVec2){0.0f, -padding},
                ImGuiChildFlags_None,
                ImGuiWindowFlags_None);
            int32_t wrap = cells_per_column;
            ImGui_BeginGroup();
            for each(game_ptr*, game, game_ptr_array_t, column_games[i]) {
                gui_ui_game_cell(
                    gui,
                    *game,
                    column_games[i],
                    false,
                    cell_width,
                    false,
                    image_height,
                    &config);
                if(--wrap > 0) {
                    ImGui_SameLine();
                } else {
                    ImGui_EndGroup();
                    wrap = cells_per_column;
                    ImGui_BeginGroup();
                }
            }
            ImGui_EndGroup();
            ImGui_EndChild();
            ImGui_PopID();
            game_ptr_array_clear(column_games[i]);
        }

        free(column_games);
        free(columns);
        game_ptr_array_clear(empty);
        ImGui_EndTable();
    }
    ImGui_PopStyleVar();
}
