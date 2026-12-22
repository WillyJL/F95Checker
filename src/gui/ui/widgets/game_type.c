#include "../_ui.h"

float32_t gui_ui_game_type_width(gui_t* gui) {
    const float32_t font_size = ImGui_GetFontSize();
    if(gui->ui_state.type_label_font_size != font_size) {
        float32_t width = 0.0f;
        for(game_type_t type = 0; type < _GAME_TYPE_MAX; type++) {
            if(game_type[type].name == NULL) continue;
            width = MAX(width, ImGui_CalcTextSize(game_type[type].name).x);
        }
        gui->ui_state.type_label_width = width + gui_ui_size(gui, 8.0f);
        gui->ui_state.type_label_font_size = font_size;
    }
    return gui->ui_state.type_label_width;
}

void gui_ui_game_type(gui_t* gui, game_t* game, bool wide) {
    const game_type_info_t* type = &game_type[game->type];
    const bool quick_filter = gui->app->settings->quick_filters;

    gui_ui_framed_text_begin(gui, type->color, quick_filter);
    if(!wide) {
        if(ImGui_SmallButton(type->name) && quick_filter) {
            // TODO: add type filter
        }
        gui_ui_framed_text_end(gui, quick_filter);
        return;
    }
    // Without vertical padding, moved down by it to line up with the text in other columns
    const float32_t y_padding = gui->style->FramePadding.y;
    ImGui_PushStyleVarImVec2(ImGuiStyleVar_FramePadding, (ImVec2){gui_ui_size(gui, 4.0f), 0.0f});
    ImGui_BeginGroup();
    ImGui_SetCursorPosY(ImGui_GetCursorPosY() + y_padding);
    const bool clicked = ImGui_ButtonEx(type->name, (ImVec2){gui_ui_game_type_width(gui), 0.0f});
    ImGui_EndGroup();
    ImGui_PopStyleVar();
    if(clicked && quick_filter) {
        // TODO: add type filter
    }
    gui_ui_framed_text_end(gui, quick_filter);
}
