#include "../_ui.h"

void gui_ui_datestamp_format(gui_t* gui, datestamp_t datestamp, const char* alt, m_string_ptr out) {
    // Local time, like the Python version
    if(datestamp == 0 && alt != NULL) {
        m_string_set_cstr(out, alt);
        return;
    }
    char date[32];
    struct tm* tp = localtime(&datestamp);
    const size_t res = tp != NULL ? strftime(
                                        date,
                                        sizeof(date),
                                        m_string_get_cstr(gui->app->settings->datestamp_format),
                                        tp) :
                                    0;
    if(res == 0 && !m_string_empty_p(gui->app->settings->datestamp_format)) {
        m_string_set_cstr(out, "Bad strftime() format!");
    } else {
        m_string_set_cstrn(out, date, res);
    }
}

void gui_ui_datestamp(gui_t* gui, datestamp_t datestamp, const char* alt) {
    m_string_t date;
    m_string_init(date);
    gui_ui_datestamp_format(gui, datestamp, alt, date);
    ImGui_PushFont(gui->fonts.mono);
    ImGui_TextUnformatted(m_string_get_cstr(date));
    ImGui_PopFont();
    m_string_clear(date);
}
