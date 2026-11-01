#pragma once

#include <plat/plat.h>

typedef time_t timestamp_t;
#define M_OPL_timestamp_t() M_INT_OPLIST(int64_t)

typedef time_t datestamp_t;
#define M_OPL_datestamp_t() M_INT_OPLIST(int64_t)
