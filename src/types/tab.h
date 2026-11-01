#pragma once

#include <dcimgui/dcimgui.h>
#include <fonts/mdi.h>
#include <plat/plat.h>

typedef struct db_t db_t;

#define TAB_ID_NULL (-1)

#define TAB_DEF_NAME ("New Tab")
#define TAB_DEF_ICON (mdi_heart_box)

typedef int32_t tab_id_t;
#define M_OPL_tab_id_t() M_INT_OPLIST(int32_t)

M_TUPLE_DEF2(
    tab,
    (id, tab_id_t),
    (name, m_string_t),
    (icon, m_string_t),
    (color, ImColor4),
    (position, int32_t))
#define M_OPL_tab_t()       \
    M_TUPLE_OPLIST(         \
        tab,                \
        M_OPL_tab_id_t(),   \
        M_OPL_m_string_t(), \
        M_OPL_m_string_t(), \
        M_OPL_ImColor4(),   \
        M_OPL_int32_t())

M_LIST_DUALF_DEF(tab_list, tab_t)
#define M_OPL_tab_list_t() M_LIST_DUALF_OPLIST(tab_list, M_OPL_tab_t())

void tab_list_update_positions(tab_list_ptr tabs, db_t* db);
