#include "dcimconfig.h"

#include <plat/plat_crash.h>

#ifndef NDEBUG
void dcimgui_assert_fail(const char* expr, const char* file, int line, const char* func) {
    plat_crash_detail(file, line, func, "IM_ASSERT(%s)", expr);
}
#endif
