#pragma once

#include <plat/plat.h>

typedef time_t timestamp_t;
#define M_OPL_timestamp_t() M_INT_OPLIST(int64_t)

typedef time_t datestamp_t;
#define M_OPL_datestamp_t() M_INT_OPLIST(int64_t)

// Noon UTC of the same day, so the date reads the same in most timezones
static inline datestamp_t datestamp_from_timestamp(timestamp_t timestamp) {
    const timestamp_t day = 24 * 60 * 60;
    return timestamp - (((timestamp % day) + day) % day) + day / 2;
}
