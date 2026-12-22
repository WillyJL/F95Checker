#define TEST_SUITE "types"
#include "test.h"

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
