#define TEST_SUITE "types"
#include "test.h"

#include "types/datetime.h"
#include "types/label.h"

TEST(label_short_name) {
    label_t label;
    label_init(label);
    m_string_t out;
    m_string_init(out);

    m_string_set(label->name, "Must play now");
    label_short_name(label, out);
    CHECK_MSTR(out, "Mpn");
    m_string_set(label->name, "  Two   spaces ");
    label_short_name(label, out);
    CHECK_MSTR(out, "Ts");
    m_string_set(label->name, "Ünïcode ëverywhere");
    label_short_name(label, out);
    CHECK_MSTR(out, "Üë");
    m_string_set(label->name, "");
    label_short_name(label, out);
    CHECK_MSTR(out, "");

    m_string_clear(out);
    label_clear(label);
}

TEST(datestamp_with_date) {
    const char* tz = getenv("TZ");
    char* old_tz = tz != NULL ? strdup(tz) : NULL;
    setenv("TZ", "UTC", 1);
    tzset();

    // 2024-03-15 12:00 UTC
    const datestamp_t base = 1710504000;
    const datestamp_t moved = datestamp_with_date(base, 20, 6, 2023);
    // 31st of February goes back to the 29th in a leap year
    const datestamp_t leap = datestamp_with_date(base, 31, 2, 2024);

    if(old_tz != NULL) {
        setenv("TZ", old_tz, 1);
        free(old_tz);
    } else {
        unsetenv("TZ");
    }
    tzset();
    CHECK_INT(moved, 1687262400);
    CHECK_INT(leap, 1709208000);
}
