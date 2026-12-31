#include "datetime.h"

datestamp_t datestamp_with_date(datestamp_t datestamp, int32_t day, int32_t month, int32_t year) {
    const time_t current = datestamp;
    const struct tm date = *localtime(&current);
    for(int32_t tries = 0; tries < 5; tries++, day--) {
        struct tm changed = date;
        changed.tm_mday = day;
        changed.tm_mon = month - 1;
        changed.tm_year = year - 1900;
        changed.tm_isdst = -1;
        const time_t timestamp = mktime(&changed);
        // Days past the end of the month roll over into the next one
        if(timestamp == -1 || changed.tm_mday != day) continue;
        return datestamp_from_timestamp(timestamp);
    }
    return 0;
}
