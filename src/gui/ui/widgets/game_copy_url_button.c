#include "../_ui.h"

void gui_ui_game_copy_url_button(gui_t* gui, game_t* game) {
    if(ImGui_Button(mdi_content_copy)) {
        m_string_t url;
        m_string_init(url);
        game_url_format(game, gui->app->settings->copy_urls_as_bbcode, url);
        ImGui_SetClipboardText(m_string_get_cstr(url));
        m_string_clear(url);
    }
}
