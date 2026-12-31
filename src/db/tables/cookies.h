#pragma once

#include "_table.h"

#define _COOKIES(__, COLUMN, RENAME)                     \
    COLUMN(__, key, .type = "TEXT", .primary_key = true) \
    COLUMN(__, value, .type = "TEXT", .def = "''")
DB_TABLE_DECLARE(_COOKIES, cookies, COOKIES)
