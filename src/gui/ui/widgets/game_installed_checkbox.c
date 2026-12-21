#include "../_ui.h"

void gui_ui_game_installed_checkbox(gui_t* gui, game_t* game) {
    const bool latest_installed = m_string_equal_p(game->installed, game->version);

    // Installing an older version shows as checked but without the checked colors
    bool value = !m_string_empty_p(game->installed);
    const bool changed = latest_installed ? gui_ui_checkbox(gui, "###game_installed", &value) :
                                            ImGui_Checkbox("###game_installed", &value);
    if(changed) {
        if(game_toggle_installed(game)) {
            m_string_list_t arguments;
            m_string_list_init(arguments);
            m_string_list_push_back(arguments, game->version);
            app_game_add_timeline_event(gui->app, game, GAME_TIMELINE_EVENT_INSTALLED, arguments);
            m_string_list_clear(arguments);
            app_game_changed(gui->app, game, DB_GAMES_COLUMN_updated);
        }
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_installed);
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
