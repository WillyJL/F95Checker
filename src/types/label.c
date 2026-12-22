#include "label.h"

void label_short_name(label_srcptr label, m_string_ptr out) {
    m_string_reset(out);
    const char* c = m_string_get_cstr(label->name);
    while(*c != '\0') {
        while(*c == ' ') {
            c++;
        }
        if(*c == '\0') break;
        // The whole first UTF-8 character of the word
        m_string_push_back(out, *c++);
        while(((unsigned char)*c & 0xC0) == 0x80) {
            m_string_push_back(out, *c++);
        }
        while(*c != ' ' && *c != '\0') {
            c++;
        }
    }
}
