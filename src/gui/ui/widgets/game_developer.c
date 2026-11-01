#include "../_ui.h"

void gui_ui_game_developer(gui_t* gui, game_t* game) {
    UNUSED(gui);

    ImGui_TextUnformatted(
        m_string_empty_p(game->developer) ? "Unknown" : m_string_get_cstr(game->developer));
}
