#include "../_ui.h"

void gui_ui_game_open_folder_button(
    gui_t* gui,
    game_t* game,
    const char* label,
    const char* executable) {
    const bool no_executables = m_string_list_empty_p(game->executables);
    if(no_executables) {
        ImGui_PushStyleVar(ImGuiStyleVar_Alpha, gui->style->Alpha * 0.5f);
    }
    const bool clicked = ImGui_Button(label);
    if(no_executables) {
        ImGui_PopStyleVar();
    }

    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        gui_ui_game_exes_copy(gui, &game, 1, executable);
    } else if(clicked) {
        gui_ui_game_open_folder(gui, game, executable);
    }
}
