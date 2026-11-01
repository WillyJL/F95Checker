// clang-format Language: Cpp
#pragma once

#include <plat/plat.h>

typedef struct {
    const char* name;
    const char* type;
    const char* def;
    bool primary_key;
    bool autoincrement;
    const char* extra;
} db_column_t;

typedef struct {
    const char* prev;
    const char* name;
} db_rename_t;

typedef struct {
    const char* name;
    const db_column_t* columns;
    size_t columns_count;
    const db_rename_t* renames;
    size_t renames_count;
} db_table_t;

#define DB_COLUMN_ENUM(enum_prefix, column, ...) enum_prefix##_##column,
#define DB_COLUMN_ITEM(enum_prefix, column, ...) [enum_prefix##_##column] = {#column, __VA_ARGS__},
#define DB_RENAME_ITEM(empty, old_name, new_name) {.prev = #old_name, .name = #new_name},
#define DB_EMPTY(...)

// Column defaults from parenthesized defines, eg. ("text") -> "'text'" and (6) -> "6"
#define _DB_UNPAREN(...)    __VA_ARGS__
#define DB_DEF_TEXT(define) "'" _DB_UNPAREN define "'"
#define DB_DEF_INT(define)  XSTR(_DB_UNPAREN define)

#define DB_TABLE_DECLARE(TABLE_MACRO, lower, upper)                \
    typedef enum {                                                 \
        TABLE_MACRO(DB_##upper##_COLUMN, DB_COLUMN_ENUM, DB_EMPTY) \
    } db_##lower##_column_t;
#define DB_TABLE_DEFINE(TABLE_MACRO, lower, upper)                   \
    static const db_column_t _db_##lower##_columns[] = {             \
        TABLE_MACRO(DB_##upper##_COLUMN, DB_COLUMN_ITEM, DB_EMPTY)}; \
    static const db_rename_t _db_##lower##_renames[] = {             \
        TABLE_MACRO(DB_EMPTY, DB_EMPTY, DB_RENAME_ITEM)};            \
    static const db_table_t db_##lower##_table = {                   \
        .name = #lower,                                              \
        .columns = _db_##lower##_columns,                            \
        .columns_count = ARRAY_LEN(_db_##lower##_columns),           \
        .renames = _db_##lower##_renames,                            \
        .renames_count = ARRAY_LEN(_db_##lower##_renames),           \
    };
