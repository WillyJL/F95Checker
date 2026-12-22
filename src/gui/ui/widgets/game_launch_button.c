#include "../_ui.h"

void gui_ui_game_launch_button(gui_t* gui, game_t* game, const char* label) {
    // TODO: red when executables are missing, colors and labels for starting and playing
    const bool no_executables = m_string_list_empty_p(game->executables);
    if(no_executables) {
        ImGui_PushStyleColor4(
            ImGuiCol_Text,
            gui_ui_color_alpha(gui, gui->style->Colors[ImGuiCol_TextDisabled], 0.75f));
    }
    const bool clicked = ImGui_Button(label);
    if(no_executables) {
        ImGui_PopStyleColor();
    }

    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        // TODO: open folder
    } else if(clicked) {
        // TODO: launch game
    }
}
