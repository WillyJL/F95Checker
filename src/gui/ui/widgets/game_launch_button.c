#include "../_ui.h"

#include "game/exe.h"

int32_t gui_ui_game_launch_style(
    gui_t* gui,
    const game_t* game,
    const char* executable,
    m_string_ptr label) {
    bool valid;
    if(executable != NULL) {
        const int32_t index = game_exe_find(game, executable);
        valid = index >= 0 && game_exe_valid(game, (size_t)index);
    } else {
        valid = game->executables_valid;
    }
    int32_t colors = 0;
    if(m_string_list_empty_p(game->executables)) {
        ImGui_PushStyleColor4(
            ImGuiCol_Text,
            gui_ui_color_alpha(gui, gui->style->Colors[ImGuiCol_TextDisabled], 0.75f));
        colors++;
    } else if(!valid) {
        ImGui_PushStyleColor4(ImGuiCol_Text, (ImVec4){0.87f, 0.20f, 0.20f, 1.0f});
        colors++;
    }

    // Like Python, labels that say Play say what's going on instead
    const app_launch_state_t state = app_game_launch_state(gui->app, game->id);
    if(state != APP_LAUNCH_IDLE) {
        const bool starting = state == APP_LAUNCH_STARTING;
        if(label != NULL) {
            m_string_replace_cstr(label, " Play", starting ? " Starting" : " Playing");
        }
        ImGui_PushStyleColor4(
            ImGuiCol_Text,
            starting ? (ImVec4){0.95f, 0.75f, 0.20f, 1.0f} : (ImVec4){0.30f, 0.85f, 0.35f, 1.0f});
        colors++;
    }
    return colors;
}

void gui_ui_game_launch_button(gui_t* gui, game_t* game, const char* label, const char* executable) {
    m_string_t text;
    m_string_init_set(text, label);
    const int32_t colors = gui_ui_game_launch_style(gui, game, executable, text);
    // The id stays the same when the label changes
    m_string_cat_printf(text, "###%s", label);
    const bool clicked = ImGui_Button(m_string_get_cstr(text));
    m_string_clear(text);
    ImGui_PopStyleColorEx(colors);

    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        gui_ui_game_open_folder(gui, game, executable);
    } else if(clicked) {
        gui_ui_game_launch(gui, game, executable);
    }
}
