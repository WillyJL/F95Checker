#include "../_ui.h"

void gui_ui_game_installed_checkbox(gui_t* gui, game_t* game, const char* label) {
    const bool latest_installed = m_string_equal_p(game->installed, game->version);

    // Installing an older version shows as checked but without the checked colors
    char id[128];
    snprintf(id, sizeof(id), "%s###game_installed", label);
    bool value = !m_string_empty_p(game->installed);
    const bool changed = latest_installed ? gui_ui_checkbox(gui, id, &value) :
                                            ImGui_Checkbox(id, &value);
    if(changed) {
        app_game_set_installed(gui->app, game, !latest_installed);
    }

    if(!m_string_empty_p(game->installed) && !latest_installed && ImGui_BeginItemTooltip()) {
        ImGui_PushTextWrapPos(MIN(ImGui_GetFontSize() * 35, gui->io->DisplaySize.x));
        ImGui_TextDisabled("Installed:");
        ImGui_SameLine();
        ImGui_TextUnformatted(m_string_get_cstr(game->installed));
        ImGui_TextDisabled("Latest:");
        ImGui_SameLine();
        ImGui_TextUnformatted(m_string_get_cstr(game->version));
        ImGui_TextUnformatted("Click to mark latest as installed.");
        ImGui_PopTextWrapPos();
        ImGui_EndTooltip();
    }
}
