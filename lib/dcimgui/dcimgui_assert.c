#include "dcimconfig.h"

#include <plat/plat_crash.h>

#include <string.h>

// Whether the error line is about this assert: user errors log "In window 'Name': Message" just
// before asserting "(Expr) && \"Message\"", which has no window name
static bool dcimgui_assert_logged(const char* expr, const char* error) {
    const size_t expr_len = strlen(expr);
    if(expr_len < 2 || expr[expr_len - 1] != '"') {
        return false;
    }
    const char* quote = expr + expr_len - 2;
    while(quote > expr && *quote != '"') {
        quote--;
    }
    const char* msg = quote + 1;
    const size_t msg_len = (size_t)(expr + expr_len - 1 - msg);
    const size_t error_len = strlen(error);
    return *quote == '"' && msg_len > 0 && error_len > msg_len + 2 &&
           strncmp(error + error_len - msg_len - 2, ": ", 2) == 0 &&
           strncmp(error + error_len - msg_len, msg, msg_len) == 0;
}

void dcimgui_assert_fail(const char* expr, const char* file, int line, const char* func) {
    const char* error = dcimgui_log_last_error();
    if(dcimgui_assert_logged(expr, error)) {
        plat_crash_detail(file, line, func, "IM_ASSERT(%s)\n%s", expr, error);
    }
    plat_crash_detail(file, line, func, "IM_ASSERT(%s)", expr);
}
