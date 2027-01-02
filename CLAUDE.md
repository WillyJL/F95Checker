# F95Checker

Update checker and library manager for games on F95zone. This branch holds two codebases:

- **Python version** (`main.py`, `modules/`, `common/`, `indexer/`, `external/`): the app users
  currently run. It is the reference for behavior and for the database format.
- **C rewrite** (`src/`, `tests/`, `lib/`): the replacement being built. Most work happens here.

Code style lives in [CODE_STYLE.md](CODE_STYLE.md), follow it and the style of surrounding code.

## Build and test

```sh
tools/submodules.sh                                   # after cloning, skips unused nested ones
cmake --preset debug                                  # configure (release preset also exists)
cmake --build -j $(nproc) --preset debug -t F95Checker
cmake --build --preset debug -t test                  # build and run all tests, plat ones too
./build/debug/F95Checker-tests [suite[.test] ...]     # -l lists, -v shows trace logs
./build/debug/lib/plat/plat-tests [suite[.test] ...]  # same for plat
cmake --build --preset debug -t format                # clang-format, -t lint to only check
cmake --build --preset debug -t browser-dist          # rezip browser/ after changing it, dist does too
./build/debug/F95Checker --log-level=debug            # also: -t run
tools/build.sh [linux] debug [targets...]             # configures when needed, linux: container
tools/build.sh linux release dist                     # zip in build/toolchain-linux-release
tools/smoke.sh <zip> [image...]                       # test a Linux package in other distros
```

The container (`tools/toolchain/linux.Containerfile`, Ubuntu 22.04) sets the oldest glibc releases
support, so code must build there too: no functions newer than glibc 2.35 like `strlcpy()`,
`_GNU_SOURCE` for GNU extensions like `memmem()`, no Python 3.11+ syntax in build scripts.
`tools/setup.sh linux` (or `host`) picks the toolchain `tools/exec.sh <command>` runs with, the Zed
tasks and clangd go through it. Presets build in `build/toolchain-linux-<preset>` in the container.

Packaging is in `cmake/dist.cmake`: `-t stage` installs into `<build>/stage` to run from (the
Zed Run tasks do), `-t dist` zips a stripped copy. The app is at the root with its license and
icons, the browser extensions in `browser/`, the webview in `webview/` with Qt in its own layout,
licenses in `licenses/` (add new libraries there). With `BUNDLE_RUNTIME` (on in the container)
`cmake/bundle-linux.cmake` bundles what the webview needs beyond a typical desktop: never a library
the system's own libraries in the process also use, like expat or zstd.

Running the app or anything that touches the data dir must be sandboxed, a real instance with real
user data may be running on the same machine:

```sh
HOME=$(mktemp -d /tmp/f95test.XXXX) SDL_VIDEO_DRIVER=offscreen timeout --preserve-status 5 ./build/debug/F95Checker --no-python-lock
```

Set `HOME` inline per command, don't export it in a shell you also use for git. A clean run exits
with 0, without `--preserve-status` a crash on close would hide behind `timeout`'s 124. The Python
version's lock is one per machine, `--no-python-lock` skips it so a real instance doesn't count as
already running and get its window shown.

## Architecture

```
main.c -> gui/ -> app/ -> db/, jobs/, net/, webview/ -> game/, settings/, types/, browser/
```

- `app/` owns all state (`app_t`) and is the only way to change it. The gui calls `app_*` actions
  (`app_game_changed()`, `app_tab_delete()`, ...), which keep references consistent and persist
  through `db_*`. Nothing outside `app/` and `db/` calls `db_*`.
- `db/` only persists and loads. Saves are serialized on the caller's thread into owned values and
  written on the db thread, batched in transactions, so a slow disk never blocks the UI.
- `jobs/` runs blocking work on worker threads and `net/` runs HTTP requests on a network thread.
  Both hand results back to the main thread through `plat_run_soon()`.
- `webview/` runs the integrated browser, a separate Qt executable (`webview/qt/`, only built when
  Qt6 WebEngine is found) that talks JSON lines over its stdin and stdout.
- `game/`, `settings/`, `types/` are pure data and logic, testable without a db or a window.
- Only the main thread mutates app state. Background work (refresh, images) should produce plain
  results and hand them to the main thread to apply.
- `app_t.games_generation` is bumped when views built from games need rebuilding.
- Everything but `main.c` and `webview/qt/` builds into the `F95Checker-core` library that the
  app and tests link.

## Porting from the Python version

- Before implementing something, read the Python counterpart and match its behavior, including
  edge cases and legacy data handling. Note deliberate differences in a comment.
- The C version must be able to open a database written by any Python version without losing data.
  When Python gains a field, add it to the C struct, schema, load and save even if the feature
  using it isn't ported yet. Unknown columns are dropped by migrations.
- Values from the db are validated: unknown enum ids fall back like Python does, never index
  tables with unchecked values.
- `tests/db.c` has a fixture of the Python schema; keep it in sync when Python's schema changes.

## Working on changes

- Keep changes focused on what was asked, mention other problems you notice instead of silently
  fixing them.
- Every bug fix comes with a test that fails without it. New logic in pure modules and the db gets
  tests too.
- Before considering work done: it builds without warnings, `-t test` passes, `-t lint` passes,
  and the app still starts in a sandbox. Run sanitizers (`-fsanitize=address,undefined` in a
  separate build dir under `/tmp`) for anything touching memory ownership or threads.
- Report results faithfully, including what wasn't tested.
- Keep the upcoming version at the top of `CHANGELOG.md` up to date in the same commit as a change
  users would notice. Things that come from the rewrite itself (behavior or quality that improved
  with the C version) are points under the rewrite entry. Anything else that was added, changed or
  fixed along the way gets its own entry in the usual section. Only list what is done and true,
  not plans.

## Commits

- Subject is a short scope prefix and a description: `Db: Skip column rename when new name exists`,
  `Game: Sort index with a single comparator`. Use the module or area as scope (`App`, `Db`,
  `Game`, `Gui`, `Settings`, `Browser`, `Build`, ...). Nest when useful: `plat: Log: Add level
  filtering`.
- Add a body only when it carries meaningful information the subject and diff don't, like why a
  non obvious approach was taken or a list of distinct changes in a sync commit.
- One logical change per commit, each one should build and pass tests on its own.
- Stage files explicitly, never `git add -A` or `.`.
- `lib/plat` is our own library and a submodule: commit inside it with the same convention, then
  bump it in this repo with a commit containing only the gitlink, titled `plat: <plat commit
  subject>`. Other submodules are upstream libraries, don't modify them.

## Pushing and shipping

Never push, open pull requests, tag, publish releases or otherwise ship code. The user reviews the
work and ships it themselves, and by doing so takes responsibility for the code and its quality.
