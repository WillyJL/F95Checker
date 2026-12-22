#include "../_ui.h"

#include "_games_list.h"

int32_t gui_ui_games_grid_columns(
    float32_t avail,
    float32_t padding,
    int32_t max_columns,
    float32_t min_width,
    float32_t* cell_width) {
    // Same as reducing the count until cells are wide enough, like Python
    int32_t columns = MAX(max_columns, 1);
    const float32_t fit = floorf(avail / (min_width + padding * 2));
    if(fit < (float32_t)columns) {
        columns = MAX((int32_t)fit, 1);
    }
    *cell_width = (avail - padding * 2 * columns) / columns;
    return columns;
}

void gui_ui_games_grid(gui_t* gui) {
    const settings_t* settings = gui->app->settings;
    gui_ui_games_list_tick_columns(gui, settings->table_header_outside_list);

    gui_game_cell_config_t config;
    gui_ui_game_cell_config(gui, &config);
    const float32_t padding = gui_ui_size(gui, 8.0f);
    float32_t cell_width;
    // Bounded like the settings, in case the db has something else
    const int32_t columns = gui_ui_games_grid_columns(
        ImGui_GetContentRegionAvail().x,
        padding,
        MIN(MAX(settings->grid_columns, 1), 10),
        config.min_width,
        &cell_width);
    const bool expand = cell_width > config.min_expand_width;
    const float32_t image_height = cell_width / MIN(MAX(settings->cell_image_ratio, 0.5f), 5.0f);

    ImGui_PushStyleVarImVec2(ImGuiStyleVar_CellPadding, (ImVec2){padding, padding});
    if(ImGui_BeginTableEx(
           "###game_grid",
           columns,
           ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_NoHostExtendY |
               ImGuiTableFlags_SizingFixedSame | ImGuiTableFlags_NoSavedSettings,
           (ImVec2){0.0f, -ImGui_GetFrameHeightWithSpacing()},
           0.0f)) {
        for(int32_t i = 0; i < columns; i++) {
            ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        }
        gui_ui_games_sync_scroll(gui);

        game_ptr_array_t* shown = gui_ui_shown_games(gui);
        if(shown != NULL) {
            for each(game_ptr*, game, game_ptr_array_t, *shown) {
                ImGui_TableNextColumn();
                gui_ui_game_cell(
                    gui,
                    *game,
                    *shown,
                    true,
                    cell_width,
                    expand,
                    image_height,
                    &config);
            }
        }
        ImGui_EndTable();
    }
    ImGui_PopStyleVar();
}
