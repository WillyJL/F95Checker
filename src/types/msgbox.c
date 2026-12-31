#include "msgbox.h"

msgbox_t* msgbox_init(msgbox_level_t level, const char* title, const char* message) {
    plat_assert(level < _MSGBOX_LEVEL_MAX);

    msgbox_t* msgbox = malloc(sizeof(msgbox_t));
    msgbox->level = level;
    m_string_init_set(msgbox->title, title);
    m_string_init_set(msgbox->message, message);
    m_string_init(msgbox->more);
    return msgbox;
}

void msgbox_free(msgbox_t* msgbox) {
    m_string_clear(msgbox->title);
    m_string_clear(msgbox->message);
    m_string_clear(msgbox->more);
    free(msgbox);
}
