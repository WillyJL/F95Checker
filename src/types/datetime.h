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

// Same time of day on another date in local time, invalid days like the 31st of a shorter month go
// back to the last valid one like Python. 0 if there is none.
datestamp_t datestamp_with_date(datestamp_t datestamp, int32_t day, int32_t month, int32_t year);
