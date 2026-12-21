#include "../_ui.h"

void gui_ui_game_status(gui_t* gui, game_t* game) {
    const game_status_info_t* status = &game_status[game->status];
    const bool quick_filter = gui->app->settings->quick_filters;

    ImVec2 pos = {};
    if(quick_filter) {
        ImGui_BeginGroup();
        pos = ImGui_GetCursorPos();
    }
    ImGui_TextColored(status->color, "%s", status->icon);
    if(quick_filter) {
        ImGui_SetCursorPos(pos);
        if(ImGui_InvisibleButton("###game_status", ImGui_GetItemRectSize(), ImGuiButtonFlags_None)) {
            // TODO: add status filter
        }
        ImGui_EndGroup();
    }
}
