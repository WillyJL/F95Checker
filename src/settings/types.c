#include "types.h"

#include <fonts/mdi.h>

const display_mode_info_t display_mode[] = {
    [DISPLAY_MODE_LIST] = {.icon = mdi_view_agenda_outline},
    [DISPLAY_MODE_GRID] = {.icon = mdi_view_grid_outline},
    [DISPLAY_MODE_KANBAN] = {.icon = mdi_view_week_outline},
};

const tag_highlight_info_t tag_highlight[] = {
    [TAG_HIGHLIGHT_NONE] = {.color = {0.3f, 0.3f, 0.3f, 1.0f}},
    [TAG_HIGHLIGHT_POSITIVE] = {.color = {0.0f, 0.6f, 0.0f, 1.0f}},
    [TAG_HIGHLIGHT_NEGATIVE] = {.color = {0.6f, 0.0f, 0.0f, 1.0f}},
    [TAG_HIGHLIGHT_CRITICAL] = {.color = {0.0f, 0.0f, 0.0f, 1.0f}},
};
