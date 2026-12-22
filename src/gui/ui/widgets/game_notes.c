#include "../_ui.h"

// Edits only the first line, the rest is kept as is
void gui_ui_game_notes(gui_t* gui, game_t* game, float32_t width) {
    const char* notes = m_string_get_cstr(game->notes);
    const char* newline = strchr(notes, '\n');
    m_string_t first_line;
    m_string_init(first_line);
    m_string_set_cstrn(
        first_line,
        notes,
        newline != NULL ? (size_t)(newline - notes) : m_string_size(game->notes));

    if(width <= 0.0f) {
        width = ImGui_GetContentRegionAvail().x - 2 * gui->style->ItemSpacing.x;
    }
    ImGui_SetNextItemWidth(width);
    if(gui_ui_input_text(gui, "###game_notes", NULL, first_line, ImGuiInputTextFlags_None)) {
        if(newline != NULL) {
            m_string_cat_cstr(first_line, newline);
        }
        m_string_swap(game->notes, first_line);
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_notes);
    }

    m_string_clear(first_line);
}
