#include "../_ui.h"

void gui_ui_tab_name(gui_t* gui, tab_ptr tab, m_string_ptr out) {
    if(tab == NULL) {
        m_string_set(
            out,
            gui->app->settings->default_tab_is_new ? mdi_alert_decagram " New" :
                                                     mdi_heart_box " Default");
        return;
    }
    m_string_printf(
        out,
        "%s %s",
        m_string_get_cstr(tab->icon),
        m_string_empty_p(tab->name) ? TAB_DEF_NAME : m_string_get_cstr(tab->name));
}

void gui_ui_tab(gui_t* gui, tab_ptr tab) {
    const ImColor4 color = (tab != NULL && tab->color.w != 0.0f) ?
                               tab->color :
                               gui->app->settings->style_accent;
    m_string_t text;
    m_string_init(text);
    gui_ui_tab_name(gui, tab, text);
    gui_ui_framed_text_begin(gui, color, false);
    ImGui_SmallButton(m_string_get_cstr(text));
    gui_ui_framed_text_end(gui, false);
    m_string_clear(text);
}
