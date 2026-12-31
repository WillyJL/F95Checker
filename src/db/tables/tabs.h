#pragma once

#include "_table.h"

#define _TABS(__, COLUMN, RENAME)                                                 \
    COLUMN(__, id, .type = "INTEGER", .primary_key = true, .autoincrement = true) \
    COLUMN(__, name, .type = "TEXT", .def = DB_DEF_TEXT(TAB_DEF_NAME))            \
    COLUMN(__, icon, .type = "TEXT", .def = DB_DEF_TEXT(TAB_DEF_ICON))            \
    COLUMN(__, color, .type = "TEXT", .def = "NULL")                              \
    COLUMN(__, position, .type = "INTEGER", .def = "0")
DB_TABLE_DECLARE(_TABS, tabs, TABS)
