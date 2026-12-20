#include "../_ui.h"

void gui_ui_game_rating(gui_t* gui, game_t* game) {
    ImVec2 prev_pos = ImGui_GetCursorPos();
    ImGui_BeginGroup();
    for(uint8_t i = 0; i < 5; i++) {
        if(game->rating >= i + 1) {
            ImGui_TextColored(gui->app->settings->style_accent, mdi_star);
        } else {
            ImVec2 star_pos = ImGui_GetCursorPos();
            ImGui_TextUnformatted(mdi_star_outline);
            if(game->rating > i) {
                ImGui_SameLineEx(0, 0);
                ImGui_SetCursorPos(star_pos);
                ImGui_TextColored(gui->app->settings->style_accent, mdi_star_half);
            }
        }
        ImGui_SameLineEx(0, 0);
    }
    ImGui_EndGroup();
    ImVec2 rating_size = ImGui_GetItemRectSize();

    ImGui_SetCursorPos(prev_pos);
    ImGui_InvisibleButton("###game_rating", rating_size, ImGuiButtonFlags_None);
    if(ImGui_IsItemActive()) {
        float32_t left_x = ImGui_GetItemRectMin().x;
        float32_t mouse_x = ImGui_GetMousePos().x;
        float32_t rounded_doubled = roundf((mouse_x - left_x) * 10 / rating_size.x);
        game->rating = CLAMP(rounded_doubled, 0.0f, 10.0f) / 2;
    } else if(ImGui_IsItemDeactivated()) {
        db_save_game(gui->app->db, game, DB_GAMES_COLUMN_rating);
        gui->ui_state.need_game_index_rebuild = true;
    }
}
