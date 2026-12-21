#include "../_ui.h"

void gui_ui_game_finished_checkbox(gui_t* gui, game_t* game) {
    const m_string_t* current = m_string_empty_p(game->installed) ? &game->version :
                                                                    &game->installed;
    const bool installed_finished = m_string_equal_p(game->finished, *current);

    // Finishing an older version shows as checked but without the checked colors
    bool value = !m_string_empty_p(game->finished);
    const bool changed = installed_finished ? gui_ui_checkbox(gui, "###game_finished", &value) :
                                              ImGui_Checkbox("###game_finished", &value);
    if(changed) {
        if(game_toggle_finished(game)) {
            m_string_list_t arguments;
            m_string_list_init(arguments);
            m_string_list_push_back(arguments, game->version);
            app_game_add_timeline_event(gui->app, game, GAME_TIMELINE_EVENT_FINISHED, arguments);
            m_string_list_clear(arguments);
        }
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_finished);
    }

    if(!m_string_empty_p(game->finished) && !installed_finished && ImGui_BeginItemTooltip()) {
        ImGui_PushTextWrapPos(MIN(ImGui_GetFontSize() * 35, gui->io->DisplaySize.x));
        ImGui_TextDisabled("Finished:");
        ImGui_SameLine();
        ImGui_TextUnformatted(m_string_get_cstr(game->finished));
        ImGui_TextDisabled("Installed:");
        ImGui_SameLine();
        ImGui_TextUnformatted(
            m_string_empty_p(game->installed) ? "N/A" : m_string_get_cstr(game->installed));
        ImGui_TextUnformatted("Click to mark installed as finished.");
        ImGui_PopTextWrapPos();
        ImGui_EndTooltip();
    }
}
