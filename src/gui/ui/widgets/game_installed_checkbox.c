#include "../_ui.h"

void gui_ui_game_set_installed(gui_t* gui, game_t* game, bool installed) {
    if(!game_set_installed(game, installed)) return;
    if(installed) {
        m_string_list_t arguments;
        m_string_list_init(arguments);
        m_string_list_push_back(arguments, game->version);
        app_game_add_timeline_event(gui->app, game, GAME_TIMELINE_EVENT_INSTALLED, arguments);
        m_string_list_clear(arguments);
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_updated);
    }
    app_game_changed(gui->app, game, DB_GAMES_COLUMN_installed);
}

void gui_ui_game_installed_checkbox(gui_t* gui, game_t* game, const char* label) {
    const bool latest_installed = m_string_equal_p(game->installed, game->version);

    // Installing an older version shows as checked but without the checked colors
    char id[128];
    snprintf(id, sizeof(id), "%s###game_installed", label);
    bool value = !m_string_empty_p(game->installed);
    const bool changed = latest_installed ? gui_ui_checkbox(gui, id, &value) :
                                            ImGui_Checkbox(id, &value);
    if(changed) {
        gui_ui_game_set_installed(gui, game, !latest_installed);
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
