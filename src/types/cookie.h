#pragma once

#include <plat/plat.h>

M_DICT_DEF2(cookie_dict, m_string_t, m_string_t)
#define M_OPL_cookie_dict_t() M_DICT_OPLIST(cookie_dict, M_OPL_m_string_t(), M_OPL_m_string_t())
