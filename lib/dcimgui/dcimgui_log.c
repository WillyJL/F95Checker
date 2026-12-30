#include "dcimconfig.h"

#include <plat/plat_log.h>

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define PFX "ImGui"

void dcimgui_log(const char* fmt, ...) {
    char text[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    // Lines end in a newline that our log adds itself
    size_t len = strlen(text);
    while(len > 0 && text[len - 1] == '\n') {
        text[--len] = '\0';
    }
    // Frame count prefix like "[00123] ", our log has its own time
    const char* msg = text;
    if(msg[0] == '[') {
        const char* end = msg + 1;
        while(isdigit((unsigned char)*end)) {
            end++;
        }
        if(end > msg + 1 && end[0] == ']' && end[1] == ' ') {
            msg = end + 2;
        }
    }
    // Only recoverable errors are logged unless more is enabled from the debug log window
    const plat_log_level_t level = strstr(msg, "[imgui-error]") != NULL ? PLAT_LOG_LEVEL_ERROR :
                                                                          PLAT_LOG_LEVEL_DEBUG;
    plat_log_printf(level, PFX, "%s", msg);
}
