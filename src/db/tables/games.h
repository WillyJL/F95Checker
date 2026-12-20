#pragma once

#include "_table.h"

#define _GAMES(__, COLUMN, RENAME)                                                \
    COLUMN(__, id, .type = "INTEGER", .primary_key = true)                        \
    COLUMN(__, custom, .type = "INTEGER", .def = "NULL")                          \
    COLUMN(__, name, .type = "TEXT", .def = "''")                                 \
    COLUMN(__, version, .type = "TEXT", .def = "'Unchecked'")                     \
    COLUMN(__, developer, .type = "TEXT", .def = "''")                            \
    COLUMN(__, type, .type = "INTEGER", .def = "23") /* GAME_TYPE_UNCHECKED */    \
    COLUMN(__, status, .type = "INTEGER", .def = "5") /* GAME_STATUS_UNCHECKED */ \
    COLUMN(__, url, .type = "TEXT", .def = "''")                                  \
    COLUMN(__, added_on, .type = "INTEGER", .def = "0")                           \
    COLUMN(__, last_updated, .type = "INTEGER", .def = "0")                       \
    COLUMN(__, last_full_check, .type = "INTEGER", .def = "0")                    \
    COLUMN(__, last_check_version, .type = "TEXT", .def = "''")                   \
    COLUMN(__, last_launched, .type = "INTEGER", .def = "0")                      \
    COLUMN(__, playtime, .type = "REAL", .def = "0")                              \
    COLUMN(__, score, .type = "REAL", .def = "0")                                 \
    COLUMN(__, votes, .type = "INTEGER", .def = "0")                              \
    COLUMN(__, rating, .type = "REAL", .def = "0")                                \
    COLUMN(__, finished, .type = "TEXT", .def = "''")                             \
    COLUMN(__, installed, .type = "TEXT", .def = "''")                            \
    COLUMN(__, updated, .type = "INTEGER", .def = "NULL")                         \
    COLUMN(__, archived, .type = "INTEGER", .def = "0")                           \
    COLUMN(__, executables, .type = "TEXT", .def = "'[]'")                        \
    COLUMN(__, launch_wrapper, .type = "TEXT", .def = "'{}'")                     \
    COLUMN(__, description, .type = "TEXT", .def = "''")                          \
    COLUMN(__, changelog, .type = "TEXT", .def = "''")                            \
    COLUMN(__, tags, .type = "TEXT", .def = "'[]'")                               \
    COLUMN(__, unknown_tags, .type = "TEXT", .def = "'[]'")                       \
    COLUMN(__, unknown_tags_flag, .type = "INTEGER", .def = "0")                  \
    COLUMN(__, labels, .type = "TEXT", .def = "'[]'")                             \
    COLUMN(__, tab, .type = "INTEGER", .def = "NULL")                             \
    COLUMN(__, notes, .type = "TEXT", .def = "''")                                \
    COLUMN(__, image_url, .type = "TEXT", .def = "''")                            \
    COLUMN(__, previews_urls, .type = "TEXT", .def = "'[]'")                      \
    COLUMN(__, downloads, .type = "TEXT", .def = "'[]'")                          \
    COLUMN(__, reviews_total, .type = "INTEGER", .def = "0")                      \
    COLUMN(__, reviews, .type = "TEXT", .def = "'[]'")                            \
    RENAME(__, executable, executables)                                           \
    RENAME(__, last_full_refresh, last_full_check)                                \
    RENAME(__, last_refresh_version, last_check_version)                          \
    RENAME(__, played, finished)                                                  \
    RENAME(__, last_played, last_launched)
DB_TABLE_DECLARE(_GAMES, games, GAMES)
