#include "../_ui.h"

void gui_ui_game_tab(gui_t* gui, game_t* game) {
    // Grouped like the labels, the tab alone is disabled and never hovered
    ImGui_BeginGroup();
    ImGui_TextDisabled("Tab:");
    ImGui_SameLine();
    gui_ui_tab(gui, game->tab);
    ImGui_EndGroup();
    if(ImGui_BeginPopupContextItemEx("###tab_context", ImGuiPopupFlags_MouseButtonRight)) {
        ImGui_TextUnformatted("Move To:");
        ImGui_Separator();
        game_ptr_array_t games;
        game_ptr_array_init(games);
        game_ptr_array_push_back(games, game);
        gui_ui_game_tab_select(gui, game, games);
        game_ptr_array_clear(games);
        ImGui_EndPopup();
    }
}
