#include "app.h"

#define PFX "App"

void app_msgbox_push(app_t* app, msgbox_t* msgbox) {
    PLAT_LOG_D(
        PFX,
        "Message '%s': %s",
        m_string_get_cstr(msgbox->title),
        m_string_get_cstr(msgbox->message));
    msgbox_ptr_list_push_back(app->msgboxes, msgbox);
}

msgbox_t* app_msgbox_pop(app_t* app) {
    if(msgbox_ptr_list_empty_p(app->msgboxes)) return NULL;
    msgbox_t* msgbox;
    msgbox_ptr_list_pop_front(&msgbox, app->msgboxes);
    return msgbox;
}
