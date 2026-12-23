#include "../_ui.h"

void gui_ui_game_open_url_button(gui_t* gui, game_t* game, const char* label) {
    const bool clicked = ImGui_Button(label);
    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        m_string_t url;
        m_string_init(url);
        game_url_format(game, gui->app->settings->copy_urls_as_bbcode, url);
        ImGui_SetClipboardText(m_string_get_cstr(url));
        m_string_clear(url);
    } else if(clicked) {
        app_open_webpage(gui->app, m_string_get_cstr(game->url));
    }
}
