#pragma once

#include <plat/plat.h>

typedef enum : uint8_t {
    MSGBOX_LEVEL_INFO,
    MSGBOX_LEVEL_WARN,
    MSGBOX_LEVEL_ERROR,
    _MSGBOX_LEVEL_MAX,
} msgbox_level_t;

// Message for the user, also used as the error result of background work
typedef struct {
    msgbox_level_t level;
    m_string_t title;
    m_string_t message;
    // Technical details, collapsed by default and hidden if empty
    m_string_t more;
} msgbox_t;

msgbox_t* msgbox_init(msgbox_level_t level, const char* title, const char* message);
void msgbox_free(msgbox_t* msgbox);

M_LIST_DUALF_DEF(msgbox_ptr_list, msgbox_t*, M_PTR_OPLIST)
#define M_OPL_msgbox_ptr_list_t() M_LIST_DUALF_OPLIST(msgbox_ptr_list, M_PTR_OPLIST)
