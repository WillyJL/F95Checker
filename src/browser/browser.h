#pragma once

#include <plat/plat.h>

typedef enum : int64_t {
    BROWSER_HASH_INTEGRATED = 0,
    BROWSER_HASH_CUSTOM = -1,
} browser_hash_t;
#define M_OPL_browser_hash_t() M_INT_OPLIST(int64_t)

M_TUPLE_DEF2(
    browser,
    (name, m_string_t),
    (hash, browser_hash_t),
    (args_regular, m_string_list_t),
    (args_private, m_string_list_t))
#define M_OPL_browser_t()        \
    M_TUPLE_OPLIST(              \
        browser,                 \
        M_OPL_m_string_t(),      \
        M_OPL_browser_hash_t(),  \
        M_OPL_m_string_list_t(), \
        M_OPL_m_string_list_t())

M_LIST_DUALF_DEF(browser_list, browser_t)
#define M_OPL_browser_list_t() M_LIST_DUALF_OPLIST(browser_list, M_OPL_browser_t())

void browser_discover_installed(browser_list_ptr browsers);
