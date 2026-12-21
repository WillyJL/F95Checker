# Code style

Applies to the C rewrite in `src/` and `tests/`, and to `lib/plat`. Formatting is enforced by
`.clang-format`; run `cmake --build --preset Debug -t format` before committing, `-t lint` checks it.

## Language and types

- C23 with GNU extensions (`-std=gnu23`), built with clang. Warnings are errors.
- Use fixed width types: `int32_t`, `uint8_t`, `size_t`, and plat's `float32_t`/`float64_t`
  instead of `int`, `float` and `double`. `int` is fine where an API demands it (`main()`,
  callbacks).
- Typed enums (`typedef enum : uint8_t { ... } name_t;`) when the size matters for storage.
- Use `bool` from C23, and `NULL` rather than `nullptr`.

## Naming

- `snake_case` for everything except macros and enum members.
- Functions are prefixed by their module: `db_load_games()`, `app_tab_delete()`,
  `gui_ui_game_rating()`. Internal helpers of a file are `static` and follow the same naming.
- Structs are `typedef struct name_t { ... } name_t;` (or anonymous when never forward
  declared). Pointer typedefs from M\*LIB use `_ptr`.
- Enum members are `SCREAM_CASE` with the type as prefix: `GAME_STATUS_COMPLETED`.
- Boundary and internal members are prefixed with `_`: `_GAME_TAG_MAX`, `_PLAT_OS_MIN`.
- Files and headers internal to a module are prefixed with `_`: `db/_db.h`, `ui/_ui.h`. Only the
  module itself includes them (tests may too).
- Object lifecycle is `name_init()` / `name_free()`. Init functions that can fail return `NULL`.

## Structure

- One module per directory, its public header named after it (`db/db.h`). Keep headers minimal and
  `#pragma once`.
- Include the file's own header first, then internal headers, then libraries in `<>`, then other
  modules in `""` relative to `src/`.
- Each `.c` file that logs defines its prefix at the top, `#define PFX "Db"`, or gets it from its
  module's internal header.
- Pure modules (`game/`, `settings/`, `types/`) must not depend on `db/`, `app/` or `gui/`.
- Prefer table driven code (`game_type[]`, column tables) and X-macros where they remove real
  duplication, like the db column definitions. Don't build abstractions for one use.

## Libraries

- M\*LIB (`lib/plat/lib/mlib`) for containers and strings: `m_string_t`, `M_LIST_DUALF_DEF`,
  `M_ARRAY_DEF`, `M_DICT_*`. Iterate with plat's `for each(type*, name, container_t, container)`.
- plat for anything OS related: paths (`plat_path_t`), threads, mutexes, semaphores, time, logs,
  asserts, crash handling. Don't call OS APIs directly when plat has it, extend plat instead.
- json-c for JSON columns, sqlite3 only inside `db/`.
- Vendored libraries are submodules under `lib/`, built static with their tests, examples and
  extras turned off in CMake.

## Errors and asserts

- `plat_assert()` for programming errors and invariants, `db_assert()` for sqlite results.
- Data coming from the db, the network or the user is never trusted: validate enums and indices
  before using them to index tables, fall back to a sane default (like Python falls back to
  `Unknown`).
- `plat_crash()` only when continuing would corrupt state.

## Logging

- `PLAT_LOG_E/W/I/D/T(PFX, fmt, ...)`.
- Info: few, user relevant milestones (startup, backups, migrations).
- Debug: lifecycle and summaries (opened db, loaded N games, created/deleted objects).
- Trace: per item and per operation detail (each loaded row, each save, position changes).

## Comments

- Use `//` comments, no inline trailing comments except short enum/column annotations.
- Explain why, or what isn't obvious from reading the code (threading rules, compatibility with
  the Python version, ordering requirements). Don't narrate what the code does.

## Tests

- Tests live in `tests/`, one file per suite, `#define TEST_SUITE "name"` before including
  `test.h`. Tests for plat go in `lib/plat/tests/`, which works the same way.
- `TEST(name) { ... }` with `CHECK`, `CHECK_INT`, `CHECK_FLOAT`, `CHECK_STR`, `CHECK_MSTR`. Checks
  return from the test on failure, so only use them directly in test bodies.
- Anything touching files uses `test_temp_dir_init()` and passes the dir to `app_init()` or
  `db_init()`; never the real data dir.
- Persistence tests reopen the app and check what came back from the db.
