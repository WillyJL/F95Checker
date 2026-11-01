#pragma once

#include "_table.h"

#define _LABELS(__, COLUMN, RENAME)                                               \
    COLUMN(__, id, .type = "INTEGER", .primary_key = true, .autoincrement = true) \
    COLUMN(__, name, .type = "TEXT", .def = "''")                                 \
    COLUMN(__, color, .type = "TEXT", .def = DB_DEF_TEXT(LABEL_DEF_COLOR))        \
    COLUMN(__, position, .type = "INTEGER", .def = "0")
DB_TABLE_DECLARE(_LABELS, labels, LABELS)
