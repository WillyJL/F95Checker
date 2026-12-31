#include "../_ui.h"

void gui_ui_game_score(gui_t* gui, game_t* game) {
    UNUSED(gui);

    ImGui_BeginGroup();
    ImGui_Text("%.1f", game->score);
    ImGui_SameLine();
    ImGui_TextDisabled("(%u)", game->votes);
    ImGui_EndGroup();
    if(ImGui_BeginItemTooltip()) {
        ImGui_Text("Weighted: %.2f", game_score_weighted(game));
        ImGui_EndTooltip();
    }
}
