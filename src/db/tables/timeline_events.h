#pragma once

#include "_table.h"

#define _TIMELINE_EVENTS(__, COLUMN, RENAME)              \
    COLUMN(__, game_id, .type = "INTEGER", .def = "NULL") \
    COLUMN(__, type, .type = "INTEGER", .def = "1")       \
    COLUMN(__, timestamp, .type = "INTEGER", .def = "0")  \
    COLUMN(__, arguments, .type = "TEXT", .def = "'[]'")
DB_TABLE_DECLARE(_TIMELINE_EVENTS, timeline_events, TIMELINE_EVENTS)
