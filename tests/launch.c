#define TEST_SUITE "launch"
#include "test.h"

#include "app/app.h"
#include "game/exe.h"

#include <json-c/json.h>

#if PLAT_OS != PLAT_OS_WINDOWS

#include <sys/stat.h>

typedef struct {
    plat_path_t* dir;
    app_t* app;
    game_t* game;
    // Records its working dir, arguments and XDG_SESSION_TYPE to out.txt next to it, then sleeps
    // for $SLEEP seconds
    plat_path_t* recorder;
    plat_path_t* out;
} fixture_t;

static plat_path_t* fixture_path(fixture_t* f, const char* name) {
    plat_path_t* path = plat_path_dup(f->dir);
    plat_path_join(path, name);
    return path;
}

static void fixture_write(fixture_t* f, const char* name, const char* text, bool executable) {
    plat_path_t* path = fixture_path(f, name);
    plat_path_t* parent = plat_path_dup(path);
    plat_path_parent(parent);
    plat_path_mkdir(parent, true);
    plat_path_free(parent);
    plat_path_write_raw(path, text, strlen(text));
    chmod(plat_path_cstr(path), executable ? 0755 : 0644);
    plat_path_free(path);
}

static void fixture_init(fixture_t* f) {
    // Only what the launch sets should be recorded
    unsetenv("XDG_SESSION_TYPE");
    f->dir = test_temp_dir_init();
    f->app = app_init(f->dir, NULL);
    plat_assert(f->app != NULL);
    f->game = app_game_create(f->app, 1);
    m_string_set(f->game->version, "1.0");
    fixture_write(
        f,
        "recorder.sh",
        "#!/bin/sh\n"
        "out=\"$(dirname \"$0\")/out.txt\"\n"
        "printf '%s\\n' \"$PWD\" \"$@\" \"session=$XDG_SESSION_TYPE\" > \"$out.tmp\"\n"
        "mv \"$out.tmp\" \"$out\"\n"
        "sleep \"${SLEEP:-0}\"\n",
        true);
    f->recorder = fixture_path(f, "recorder.sh");
    f->out = fixture_path(f, "out.txt");
    f->app->open_util = plat_path_cstr(f->recorder);
}

static void fixture_free(fixture_t* f) {
    app_free(f->app);
    plat_path_free(f->recorder);
    plat_path_free(f->out);
    test_temp_dir_free(f->dir);
}

// Hands back results until the condition holds, false if it takes too long
#define WAIT_FOR(cond)                                   \
    ({                                                   \
        bool _done = false;                              \
        for(int32_t _i = 0; _i < 2000 && !_done; _i++) { \
            plat_run_tick();                             \
            _done = (cond);                              \
            if(!_done) plat_time_sleep_ms(5);            \
        }                                                \
        _done;                                           \
    })

// What the recorder wrote, empty until it ran
static void fixture_out(fixture_t* f, m_string_ptr out) {
    m_string_reset(out);
    if(plat_path_is_file(f->out)) plat_path_read_text(f->out, out);
}

static bool fixture_recorded(fixture_t* f) {
    return plat_path_is_file(f->out);
}

static void fixture_use_custom_browser(fixture_t* f) {
    for each(browser_t*, browser, browser_list_t, f->app->browsers) {
        if((*browser)->hash == BROWSER_HASH_CUSTOM) f->app->settings->browser = *browser;
    }
    m_string_set(f->app->settings->browser_custom_executable, plat_path_cstr(f->recorder));
    m_string_set(f->app->settings->browser_custom_arguments, "--new 'a b'");
}

static size_t fixture_launched_events(fixture_t* f, m_string_ptr last) {
    size_t count = 0;
    for each(game_timeline_event_t*, event, game_timeline_event_list_t, f->game->timeline_events) {
        if((*event)->type != GAME_TIMELINE_EVENT_LAUNCHED) continue;
        count++;
        if(last != NULL && !m_string_list_empty_p((*event)->arguments)) {
            m_string_set(last, *m_string_list_front((*event)->arguments));
        }
    }
    return count;
}

TEST(process) {
    fixture_t f;
    fixture_init(&f);
    // Not executable, gets fixed like Python
    fixture_write(&f, "Game/game.sh", "#!/bin/sh\nsleep 0.3\n", false);
    plat_path_t* exe = fixture_path(&f, "Game/game.sh");

    app_game_launch(f.app, f.game, plat_path_cstr(exe));
    const bool starting = WAIT_FOR(app_game_launch_state(f.app, 1) == APP_LAUNCH_STARTING);
    const bool executable = plat_path_is_executable(exe);
    const bool last_launched = f.game->last_launched > 0;
    m_string_t name;
    m_string_init(name);
    const size_t events = fixture_launched_events(&f, name);
    const bool stopped = WAIT_FOR(app_game_launch_state(f.app, 1) == APP_LAUNCH_IDLE);
    const float64_t playtime = f.game->playtime;
    plat_path_free(exe);
    fixture_free(&f);

    CHECK(starting);
    CHECK(executable);
    CHECK(last_launched);
    CHECK_INT(events, 1);
    CHECK_MSTR(name, "\"game.sh\"");
    m_string_clear(name);
    CHECK(stopped);
    CHECK(playtime >= 0.25 && playtime < 3.0);
}

TEST(playing) {
    fixture_t f;
    fixture_init(&f);
    fixture_write(&f, "game.sh", "#!/bin/sh\nsleep 3.5\n", true);
    plat_path_t* exe = fixture_path(&f, "game.sh");

    app_game_launch(f.app, f.game, plat_path_cstr(exe));
    const bool starting = WAIT_FOR(app_game_launch_state(f.app, 1) == APP_LAUNCH_STARTING);
    const bool playing = WAIT_FOR(app_game_launch_state(f.app, 1) == APP_LAUNCH_PLAYING);
    const float64_t live = app_game_playtime(f.app, f.game);
    const float64_t saved = f.game->playtime;
    const bool stopped = WAIT_FOR(app_game_launch_state(f.app, 1) == APP_LAUNCH_IDLE);
    const float64_t playtime = f.game->playtime;
    plat_path_free(exe);
    fixture_free(&f);

    CHECK(starting);
    CHECK(playing);
    CHECK(live >= 3.0);
    CHECK_FLOAT(saved, 0.0);
    CHECK(stopped);
    CHECK(playtime >= 3.4 && playtime < 6.0);
}

// Python loses the time since the last flush
TEST(quit_saves_playtime) {
    fixture_t f;
    fixture_init(&f);
    fixture_write(&f, "game.sh", "#!/bin/sh\nsleep 1.5\n", true);
    plat_path_t* exe = fixture_path(&f, "game.sh");

    app_game_launch(f.app, f.game, plat_path_cstr(exe));
    const bool starting = WAIT_FOR(app_game_launch_state(f.app, 1) == APP_LAUNCH_STARTING);
    plat_time_sleep_ms(500);
    app_free(f.app);
    f.app = app_init(f.dir, NULL);
    game_ptr* game = game_ptr_dict_get(f.app->games, 1);
    const float64_t playtime = game != NULL ? (*game)->playtime : 0.0;
    plat_path_free(exe);
    fixture_free(&f);

    CHECK(starting);
    CHECK(playtime >= 0.5 && playtime < 1.5);
}

TEST(wrapper) {
    fixture_t f;
    fixture_init(&f);
    fixture_write(&f, "Games/Game/game.sh", "#!/bin/sh\n", true);
    plat_path_t* base = fixture_path(&f, "Games");
    plat_path_set(f.app->settings->default_exe_dir[PLAT_OS], plat_path_cstr(base));
    m_string_t wrapper;
    m_string_init_printf(wrapper, "'%s' --exe=%%command%% 'x y'", plat_path_cstr(f.recorder));
    m_string_set(f.app->settings->default_launch_wrapper[PLAT_OS][GAME_TYPE_RENPY], wrapper);
    m_string_clear(wrapper);
    f.game->type = GAME_TYPE_RENPY;

    app_game_launch(f.app, f.game, "Game/game.sh");
    const bool recorded = WAIT_FOR(fixture_recorded(&f));
    m_string_t out;
    m_string_init(out);
    fixture_out(&f, out);
    m_string_t expected;
    m_string_init_printf(
        expected,
        "%s/Game\n--exe=%s/Game/game.sh\nx y\nsession=\n",
        plat_path_cstr(base),
        plat_path_cstr(base));
    m_string_t name;
    m_string_init(name);
    WAIT_FOR(fixture_launched_events(&f, name) == 1);

    // Unclosed quotes are an error
    m_string_set(f.game->launch_wrapper[PLAT_OS], "'oops");
    app_game_launch(f.app, f.game, "Game/game.sh");
    const bool error = WAIT_FOR(!msgbox_ptr_list_empty_p(f.app->msgboxes));
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    const bool error_title = msgbox != NULL &&
                             m_string_equal_cstr_p(msgbox->title, "Game launch error");
    if(msgbox != NULL) msgbox_free(msgbox);
    const size_t events = fixture_launched_events(&f, NULL);

    plat_path_free(base);
    fixture_free(&f);

    CHECK(recorded);
    CHECK_STR(m_string_get_cstr(out), m_string_get_cstr(expected));
    CHECK_MSTR(name, "\"Game/game.sh\"");
    CHECK(error);
    CHECK(error_title);
    CHECK_INT(events, 1);
    m_string_clear(out);
    m_string_clear(expected);
    m_string_clear(name);
}

TEST(renpy) {
    fixture_t f;
    fixture_init(&f);
    fixture_write(&f, "Game/game.sh", "#!/bin/sh\nsleep 0\n", true);
    fixture_write(&f, "Game/renpy/vc_version.py", "vc_version = 123\n", false);
    fixture_write(&f, "Game/lib/py3-linux-x86_64/deep/python", "", false);
    fixture_write(&f, "Game/lib/other/python", "", false);
    // Records the environment through the game itself
    plat_path_t* exe = fixture_path(&f, "Game/game.sh");
    m_string_t script;
    m_string_init_printf(script, "#!/bin/sh\nexec '%s' renpy\n", plat_path_cstr(f.recorder));
    plat_path_write_raw(exe, m_string_get_cstr(script), m_string_size(script));
    m_string_clear(script);
    f.app->display_wayland = true;
    f.app->display_wayland_decorations = true;

    app_game_launch(f.app, f.game, plat_path_cstr(exe));
    const bool recorded = WAIT_FOR(fixture_recorded(&f));
    m_string_t out;
    m_string_init(out);
    fixture_out(&f, out);
    plat_path_t* lib = fixture_path(&f, "Game/lib/py3-linux-x86_64/deep/python");
    plat_path_t* other = fixture_path(&f, "Game/lib/other/python");
    const bool lib_executable = plat_path_is_executable(lib);
    const bool other_executable = plat_path_is_executable(other);
    plat_path_free(lib);
    plat_path_free(other);
    plat_path_free(exe);
    fixture_free(&f);

    CHECK(recorded);
    CHECK(lib_executable);
    CHECK(!other_executable);
    CHECK(m_string_search_cstr(out, "session=x11") != M_STRING_FAILURE);
    m_string_clear(out);
}

TEST(uris_and_files) {
    fixture_t f;
    fixture_init(&f);
    fixture_use_custom_browser(&f);
    m_string_t out;
    m_string_init(out);
    m_string_list_t outs;
    m_string_list_init(outs);
    const char* launches[] = {"steam://run/1", "https://example.com/game", NULL, NULL};
    fixture_write(&f, "My Game/index.html", "", false);
    fixture_write(&f, "notes.txt", "", false);
    plat_path_t* html = fixture_path(&f, "My Game/index.html");
    plat_path_t* text = fixture_path(&f, "notes.txt");
    launches[2] = plat_path_cstr(html);
    launches[3] = plat_path_cstr(text);
    for(size_t i = 0; i < ARRAY_LEN(launches); i++) {
        remove(plat_path_cstr(f.out));
        app_game_launch(f.app, f.game, launches[i]);
        WAIT_FOR(fixture_recorded(&f));
        fixture_out(&f, out);
        m_string_list_push_back(outs, out);
    }
    const size_t events = fixture_launched_events(&f, NULL);

    m_string_t expected_html;
    m_string_init_printf(
        expected_html,
        "--new\na b\nfile://%s/My%%20Game/index.html\n",
        plat_path_cstr(f.dir));
    m_string_t expected_text;
    m_string_init_printf(expected_text, "%s\n%s\n", plat_path_cstr(f.dir), plat_path_cstr(text));
    plat_path_free(html);
    plat_path_free(text);
    fixture_free(&f);

    // Default app for URIs and other files, browser for webpages and HTML
    size_t i = 0;
    for each(m_string_t*, recorded, m_string_list_t, outs) {
        // Working dir first, it's only set for files
        const char* args = strchr(m_string_get_cstr(*recorded), '\n');
        args = args != NULL ? args + 1 : "";
        switch(i++) {
        case 0:
            CHECK_STR(args, "steam://run/1\nsession=\n");
            break;
        case 1:
            CHECK_STR(args, "--new\na b\nhttps://example.com/game\nsession=\n");
            break;
        case 2:
            CHECK(
                strncmp(args, m_string_get_cstr(expected_html), m_string_size(expected_html)) ==
                0);
            break;
        case 3:
            CHECK(
                strncmp(
                    m_string_get_cstr(*recorded),
                    m_string_get_cstr(expected_text),
                    m_string_size(expected_text)) == 0);
            break;
        }
    }
    m_string_list_clear(outs);
    m_string_clear(out);
    m_string_clear(expected_html);
    m_string_clear(expected_text);
    CHECK_INT(i, 4);
    CHECK_INT(events, 4);
}

TEST(missing) {
    fixture_t f;
    fixture_init(&f);
    plat_path_t* exe = fixture_path(&f, "Gone/game.sh");
    app_game_launch(f.app, f.game, plat_path_cstr(exe));
    const bool reported_launch = WAIT_FOR(app_exe_missing_list_size(f.app->exes_missing) == 1);
    app_game_open_folder(f.app, f.game, plat_path_cstr(exe));
    const bool reported = WAIT_FOR(app_exe_missing_list_size(f.app->exes_missing) == 2);
    // Shown in the order they happened
    bool launch_missing = false;
    bool folder_missing = false;
    for(int32_t i = 0; !app_exe_missing_list_empty_p(f.app->exes_missing); i++) {
        const app_exe_missing_t* missing = app_exe_missing_list_front(f.app->exes_missing);
        const bool same = m_string_equal_cstr_p((*missing)->executable, plat_path_cstr(exe)) &&
                          (*missing)->id == 1;
        launch_missing |= same && i == 0 && !(*missing)->folder;
        folder_missing |= same && i == 1 && (*missing)->folder;
        app_exe_missing_list_pop_front(NULL, f.app->exes_missing);
    }
    const size_t events = fixture_launched_events(&f, NULL);
    const bool never_launched = f.game->last_launched == 0;
    plat_path_free(exe);
    fixture_free(&f);

    CHECK(reported_launch);
    CHECK(reported);
    CHECK(launch_missing);
    CHECK(folder_missing);
    CHECK_INT(events, 0);
    CHECK(never_launched);
}

TEST(open_folder) {
    fixture_t f;
    fixture_init(&f);
    fixture_write(&f, "Game/game.sh", "", false);
    plat_path_t* exe = fixture_path(&f, "Game/game.sh");
    plat_path_t* folder = fixture_path(&f, "Game");

    app_game_open_folder(f.app, f.game, plat_path_cstr(exe));
    const bool recorded = WAIT_FOR(fixture_recorded(&f));
    m_string_t out;
    m_string_init(out);
    fixture_out(&f, out);
    m_string_t expected;
    m_string_init_printf(
        expected,
        "%s\n%s\nsession=\n",
        plat_path_cstr(folder),
        plat_path_cstr(folder));
    const size_t events = fixture_launched_events(&f, NULL);
    plat_path_free(exe);
    plat_path_free(folder);
    fixture_free(&f);

    CHECK(recorded);
    CHECK_STR(m_string_get_cstr(out), m_string_get_cstr(expected));
    CHECK_INT(events, 0);
    m_string_clear(out);
    m_string_clear(expected);
}

TEST(browser_extensions_open) {
    fixture_t f;
    fixture_init(&f);
    app_browser_extensions_open(f.app);
    const bool recorded = WAIT_FOR(fixture_recorded(&f));
    m_string_t out;
    m_string_init(out);
    fixture_out(&f, out);
    plat_path_t* dir = plat_path_init_self();
    plat_path_parent(dir);
    plat_path_join(dir, "browser");
    m_string_t expected;
    m_string_init_printf(expected, "\n%s\nsession=\n", plat_path_cstr(dir));
    const bool opened = m_string_end_with_str_p(out, m_string_get_cstr(expected));
    const bool msgbox = !msgbox_ptr_list_empty_p(f.app->msgboxes);
    plat_path_free(dir);
    fixture_free(&f);

    CHECK(recorded);
    CHECK(opened);
    CHECK(!msgbox);
    m_string_clear(out);
    m_string_clear(expected);
}

TEST(wine_wrapper) {
    fixture_t f;
    fixture_init(&f);
    // Fails right away with some output, like a broken prefix would
    fixture_write(&f, "Runners/Fake/wine", "#!/bin/sh\necho \"cannot run $1\"\nexit 3\n", true);
    fixture_write(&f, "Game/game.exe", "MZ fake", false);
    fixture_write(&f, "Native/game.sh", "", false);
    plat_path_t* runners = fixture_path(&f, "Runners");
    plat_path_t* runner = fixture_path(&f, "Runners/Fake/wine");
    plat_path_t* prefix = fixture_path(&f, "pfx");
    plat_path_t* exe = fixture_path(&f, "Game/game.exe");
    m_string_set_cstr(
        *m_string_list_push_back_new(f.app->settings->wine_extra_runners_dirs[PLAT_OS]),
        plat_path_cstr(runners));
    m_string_printf(
        f.game->launch_wrapper[PLAT_OS],
        "env WINEPREFIX=%s '%s' %%command%%",
        plat_path_cstr(prefix),
        plat_path_cstr(runner));

    app_game_launch(f.app, f.game, plat_path_cstr(exe));
    const bool error = WAIT_FOR(!msgbox_ptr_list_empty_p(f.app->msgboxes));
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    m_string_t message;
    m_string_init_set(message, msgbox != NULL ? m_string_get_cstr(msgbox->message) : "");
    m_string_t more;
    m_string_init_set(more, msgbox != NULL ? m_string_get_cstr(msgbox->more) : "");
    if(msgbox != NULL) msgbox_free(msgbox);
    const bool prefix_created = plat_path_is_dir(prefix);
    const bool loaded = f.app->wine_loaded &&
                        wine_match_runner(
                            f.app->wine_runners,
                            m_string_get_cstr(f.game->launch_wrapper[PLAT_OS])) != NULL;

    // Wine can't open other files, so the wrapper is skipped for them
    plat_path_t* native = fixture_path(&f, "Native/game.sh");
    m_string_t script;
    m_string_init_printf(script, "#!/bin/sh\nexec '%s' native\n", plat_path_cstr(f.recorder));
    plat_path_write_raw(native, m_string_get_cstr(script), m_string_size(script));
    m_string_clear(script);
    app_game_launch(f.app, f.game, plat_path_cstr(native));
    const bool native_launched = WAIT_FOR(fixture_recorded(&f));

    plat_path_free(native);
    plat_path_free(runners);
    plat_path_free(runner);
    plat_path_free(prefix);
    plat_path_free(exe);
    fixture_free(&f);

    CHECK(error);
    CHECK_MSTR(message, "The launch wrapper exited with code 3.\n");
    CHECK(m_string_search_cstr(more, "Log:\ncannot run ") != M_STRING_FAILURE);
    CHECK(m_string_search_cstr(more, "Command:\nenv WINEPREFIX=") != M_STRING_FAILURE);
    CHECK(prefix_created);
    CHECK(loaded);
    CHECK(native_launched);
    m_string_clear(message);
    m_string_clear(more);
}

static json_object* fixture_json_get(json_object* json, const char* key) {
    json_object* value = NULL;
    json_object_object_get_ex(json, key, &value);
    return value;
}

static void fixture_use_integrated_browser(fixture_t* f) {
    for each(browser_t*, browser, browser_list_t, f->app->browsers) {
        if((*browser)->hash == BROWSER_HASH_INTEGRATED) f->app->settings->browser = *browser;
    }
}

// Opened with the settings, the F95zone cookies and centered on the window like Python
TEST(integrated_browser) {
    fixture_t f;
    fixture_init(&f);
    fixture_use_integrated_browser(&f);
    fixture_write(
        &f,
        "webview.sh",
        "#!/bin/sh\n"
        "read config\n"
        "printf '%s\\n' \"$config\" > \"$(dirname \"$0\")/out.tmp\"\n"
        "mv \"$(dirname \"$0\")/out.tmp\" \"$(dirname \"$0\")/out.txt\"\n",
        true);
    plat_path_t* webview = fixture_path(&f, "webview.sh");
    f.app->webview_exe = plat_path_cstr(webview);
    f.app->rpc_port = 1234;
    f.app->settings->browser_private = true;
    m_string_t name;
    m_string_t value;
    m_string_init_set_cstr(name, "xf_user");
    m_string_init_set_cstr(value, "1,abc");
    cookie_dict_set_at(f.app->cookies, name, value);
    m_string_clear(name);
    m_string_clear(value);
    f.app->window_x = 100;
    f.app->window_y = 50;
    f.app->window_width = 1400;
    f.app->window_height = 1000;

    app_open_webpage(f.app, "https://f95zone.to/threads/1/");
    const bool recorded = WAIT_FOR(fixture_recorded(&f));
    // Forgotten once it exits
    const bool closed = WAIT_FOR(app_webview_array_empty_p(f.app->webviews));
    m_string_t out;
    m_string_init(out);
    fixture_out(&f, out);
    json_object* json = json_tokener_parse(m_string_get_cstr(out));
    const bool no_error = msgbox_ptr_list_empty_p(f.app->msgboxes);
    m_string_clear(out);
    plat_path_free(webview);
    fixture_free(&f);

    CHECK(recorded);
    CHECK(closed);
    CHECK(no_error);
    CHECK(json != NULL);
    CHECK_STR(json_object_get_string(fixture_json_get(json, "action")), "open");
    CHECK_STR(
        json_object_get_string(fixture_json_get(json, "url")),
        "https://f95zone.to/threads/1/");
    json_object* size = fixture_json_get(json, "size");
    CHECK_INT(json_object_get_int(json_object_array_get_idx(size, 0)), 1269);
    CHECK_INT(json_object_get_int(json_object_array_get_idx(size, 1)), 969);
    json_object* pos = fixture_json_get(json, "pos");
    CHECK_INT(json_object_get_int(json_object_array_get_idx(pos, 0)), 100 + 700 - 634);
    CHECK_INT(json_object_get_int(json_object_array_get_idx(pos, 1)), 50 + 500 - 484);
    CHECK(json_object_get_boolean(fixture_json_get(json, "private")));
    CHECK(json_object_get_boolean(fixture_json_get(json, "buttons")));
    CHECK(json_object_get_boolean(fixture_json_get(json, "extension")));
    CHECK_STR(json_object_get_string(fixture_json_get(json, "rpc_url")), "http://127.0.0.1:1234");
    json_object* cookies = fixture_json_get(json, "cookies");
    CHECK_STR(json_object_get_string(fixture_json_get(cookies, "url")), "https://f95zone.to");
    CHECK_STR(
        json_object_get_string(fixture_json_get(fixture_json_get(cookies, "values"), "xf_user")),
        "1,abc");
    json_object* style = fixture_json_get(json, "style");
    CHECK_INT(json_object_get_string_len(fixture_json_get(style, "bg")), 7);
    json_object_put(json);
}

TEST(integrated_browser_missing) {
    fixture_t f;
    fixture_init(&f);
    fixture_use_integrated_browser(&f);
    f.app->webview_exe = "/nonexistent/F95Checker-webview";
    app_open_webpage(f.app, "https://f95zone.to/");
    msgbox_t* msgbox = app_msgbox_pop(f.app);
    const bool title = msgbox != NULL &&
                       m_string_equal_cstr_p(msgbox->title, "Open webpage error");
    const bool message = msgbox != NULL &&
                         strstr(m_string_get_cstr(msgbox->message), "the integrated browser") !=
                             NULL;
    if(msgbox != NULL) msgbox_free(msgbox);
    const bool none_open = app_webview_array_empty_p(f.app->webviews);
    fixture_free(&f);

    CHECK(title);
    CHECK(message);
    CHECK(none_open);
}

#endif
