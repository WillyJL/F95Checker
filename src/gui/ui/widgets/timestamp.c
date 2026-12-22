#include "../_ui.h"

void gui_ui_timestamp_format(gui_t* gui, timestamp_t timestamp, m_string_ptr out) {
    m_string_reset(out);
    if(timestamp == 0) return;

    // Local time, like the Python version
    const char* format = m_string_get_cstr(gui->app->settings->timestamp_format);
    char buf[256];
    struct tm* tp = localtime(&timestamp);
    const size_t res = tp != NULL ? strftime(buf, sizeof(buf), format, tp) : 0;
    if(res == 0 && format[0] != '\0') {
        m_string_set(out, "Bad format!");
    } else {
        m_string_set_cstrn(out, buf, res);
    }
}
