#pragma once

#include <dcimgui/dcimgui.h>
#include <plat/plat.h>

#define LABEL_DEF_COLOR ("#696969")

typedef int32_t label_id_t;
#define M_OPL_label_id_t() M_INT_OPLIST(int32_t)

M_TUPLE_DEF2(label, (id, label_id_t), (name, m_string_t), (color, ImColor4), (position, int32_t))
#define M_OPL_label_t()     \
    M_TUPLE_OPLIST(         \
        label,              \
        M_OPL_label_id_t(), \
        M_OPL_m_string_t(), \
        M_OPL_ImColor4(),   \
        M_OPL_int32_t())

// First character of each word, like Python
void label_short_name(label_srcptr label, m_string_ptr out);

M_LIST_DUALF_DEF(label_list, label_t)
#define M_OPL_label_list_t() M_LIST_DUALF_OPLIST(label_list, M_OPL_label_t())

M_LIST_DUALF_DEF(label_ptr_list, label_ptr, M_PTR_OPLIST)
#define M_OPL_label_ptr_list_t() M_LIST_DUALF_OPLIST(label_ptr_list, M_PTR_OPLIST)
