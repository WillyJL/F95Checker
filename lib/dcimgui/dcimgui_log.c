#include "dcimconfig.h"

#include <plat/plat_log.h>

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define PFX "ImGui"

#define DCIMGUI_LOG_ERROR "[imgui-error] "

// Dear ImGui contexts are used by one thread at a time
static thread_local char dcimgui_last_error[1024];

const char* dcimgui_log_last_error(void) {
    return dcimgui_last_error;
}

// After a leading "[0123] " frame count, or str if it has none
static const char* dcimgui_log_skip_frame(const char* str) {
    if(str[0] != '[') {
        return str;
    }
    const char* end = str + 1;
    while(isdigit((unsigned char)*end)) {
        end++;
    }
    if(end > str + 1 && end[0] == ']' && end[1] == ' ') {
        return end + 2;
    }
    return str;
}

void dcimgui_log(const char* fmt, ...) {
    char text[4096];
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
    const char* msg = dcimgui_log_skip_frame(text);
    // Errors are told apart by the level, other kinds like "[focus] " are kept
    const bool error = strncmp(msg, DCIMGUI_LOG_ERROR, strlen(DCIMGUI_LOG_ERROR)) == 0;
    if(error) {
        msg += strlen(DCIMGUI_LOG_ERROR);
        snprintf(dcimgui_last_error, sizeof(dcimgui_last_error), "%s", msg);
    }
    plat_log_printf(error ? PLAT_LOG_LEVEL_ERROR : PLAT_LOG_LEVEL_DEBUG, PFX, "%s", msg);
}
