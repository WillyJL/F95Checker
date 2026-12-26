#include "_app.h"

#include <SDL3/SDL.h>
#include <stdatomic.h>

#include "game/exe.h"

#define PFX "Launch"

// Like Python, a launch that's still running after this is playing
#define APP_LAUNCH_GRACE_MS (3 * 1000)
#define APP_LAUNCH_FLUSH_MS (60 * 1000)
// Wine wrappers that exit before this show their log
#define APP_LAUNCH_WATCH_MS (15 * 1000)
#define APP_LAUNCH_LOG_MAX  (10000)

#define APP_LAUNCH_THREAD_STACK (64 * 1024)

typedef struct app_launch_t {
    app_t* app;
    game_id_t id;
    plat_time_ms_t started;

    // Tracker thread only
    plat_proc_t* proc;
    plat_time_ms_t flushed_ms;
    bool playing;
    // Wine wrapper log being watched, empty if none
    m_string_t log;
    m_string_t command;

    // Main thread only
    app_launch_state_t state;
    float64_t flushed;
} app_launch_t;
M_LIST_DUALF_DEF(app_launch_ptr_list, app_launch_t*, M_PTR_OPLIST)
#define M_OPL_app_launch_ptr_list_t() M_LIST_DUALF_OPLIST(app_launch_ptr_list, M_PTR_OPLIST)
M_DICT_DEF2(app_launch_dict, game_id_t, M_OPL_game_id_t(), app_launch_t*, M_PTR_OPLIST)

struct app_launches_t {
    plat_thread_t* thread;
    plat_mutex_t* mutex;
    plat_semaphore_t* wake;
    atomic_bool quit;
    // Tracked by the thread, under the mutex
    app_launch_ptr_list_t tracked;
    // Main thread only, the newest launch of each game until it's done
    app_launch_dict_t current;
    // Updates and jobs not handed back yet
    atomic_size_t pending;
};

typedef enum {
    APP_LAUNCH_UPDATE_PLAYING,
    APP_LAUNCH_UPDATE_FLUSH,
    APP_LAUNCH_UPDATE_DONE,
    APP_LAUNCH_UPDATE_WRAPPER_EXITED,
} app_launch_update_kind_t;

typedef struct {
    app_launch_t* launch;
    app_launch_update_kind_t kind;
    float64_t session;
    int32_t code;
    m_string_t log;
    m_string_t command;
} app_launch_update_t;

static void app_launch_free(app_launch_t* launch) {
    if(launch->proc != NULL) plat_proc_free(launch->proc);
    if(!m_string_empty_p(launch->log)) remove(m_string_get_cstr(launch->log));
    m_string_clear(launch->log);
    m_string_clear(launch->command);
    free(launch);
}

static bool app_launch_is_current(app_t* app, app_launch_t* launch) {
    app_launch_t** current = app_launch_dict_get(app->launches->current, launch->id);
    return current != NULL && *current == launch;
}

// Like Python's flush_playtime(), only the newest launch of a game counts
static void app_launch_flush(app_t* app, app_launch_t* launch, float64_t session) {
    if(!app_launch_is_current(app, launch)) return;
    game_ptr* game = game_ptr_dict_get(app->games, launch->id);
    if(game != NULL && session > launch->flushed) {
        (*game)->playtime += session - launch->flushed;
        app_game_changed(app, *game, DB_GAMES_COLUMN_playtime);
    }
    launch->flushed = session;
}

static void app_launch_update_apply(void* ctx) {
    app_launch_update_t* update = ctx;
    app_launch_t* launch = update->launch;
    app_t* app = launch->app;
    switch(update->kind) {
    case APP_LAUNCH_UPDATE_PLAYING:
        if(app_launch_is_current(app, launch)) launch->state = APP_LAUNCH_PLAYING;
        break;
    case APP_LAUNCH_UPDATE_FLUSH:
        app_launch_flush(app, launch, update->session);
        break;
    case APP_LAUNCH_UPDATE_DONE:
        app_launch_flush(app, launch, update->session);
        if(app_launch_is_current(app, launch)) {
            app_launch_dict_erase(app->launches->current, launch->id);
        }
        PLAT_LOG_D(PFX, "Game %d stopped after %.0fs", launch->id, update->session);
        app_launch_free(launch);
        break;
    case APP_LAUNCH_UPDATE_WRAPPER_EXITED: {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Game launch error",
            "The launch wrapper exited with code ");
        m_string_cat_printf(msgbox->message, "%d.\n", update->code);
        m_string_printf(
            msgbox->more,
            "Command:\n%s\n\nLog:\n%s",
            m_string_get_cstr(update->command),
            m_string_get_cstr(update->log));
        app_msgbox_push(app, msgbox);
        break;
    }
    }
    m_string_clear(update->log);
    m_string_clear(update->command);
    free(update);
    atomic_fetch_sub(&app->launches->pending, 1);
}

static app_launch_update_t* app_launch_update_init(
    app_launch_t* launch,
    app_launch_update_kind_t kind,
    float64_t session) {
    app_launch_update_t* update = malloc(sizeof(app_launch_update_t));
    update->launch = launch;
    update->kind = kind;
    update->session = session;
    update->code = 0;
    m_string_init(update->log);
    m_string_init(update->command);
    return update;
}

static void app_launch_update_post(app_launch_update_t* update) {
    atomic_fetch_add(&update->launch->app->launches->pending, 1);
    plat_run_soon(app_launch_update_apply, update);
}

static void app_launch_watch_wrapper(
    app_launch_t* launch,
    plat_time_ms_t now,
    bool exited,
    int32_t code) {
    if(m_string_empty_p(launch->log)) return;
    if(exited) {
        app_launch_update_t* update = app_launch_update_init(
            launch,
            APP_LAUNCH_UPDATE_WRAPPER_EXITED,
            0.0);
        update->code = code;
        m_string_set(update->command, launch->command);
        plat_path_t* log = plat_path_init(m_string_get_cstr(launch->log));
        plat_path_read_text(log, update->log);
        plat_path_free(log);
        m_string_strim(update->log);
        const size_t size = m_string_size(update->log);
        if(size > APP_LAUNCH_LOG_MAX) {
            m_string_right(update->log, size - APP_LAUNCH_LOG_MAX);
        }
        app_launch_update_post(update);
    } else if(now - launch->started < APP_LAUNCH_WATCH_MS) {
        return;
    }
    remove(m_string_get_cstr(launch->log));
    m_string_reset(launch->log);
}

// True once the launch is done, like Python's watch()
static bool app_launch_tick(app_launch_t* launch, plat_time_ms_t now) {
    // Alive first, it could exit right after its exit code was checked otherwise, and be done
    // without the wrapper error ever being seen
    const bool alive = plat_proc_tree_alive(launch->proc);
    int32_t code = 0;
    const bool exited = plat_proc_exited(launch->proc, &code);
    app_launch_watch_wrapper(launch, now, exited, code);
    const plat_time_ms_t session = now - launch->started;
    if(!alive) {
        // The main thread frees the launch once it gets this
        plat_proc_free(launch->proc);
        launch->proc = NULL;
        app_launch_update_post(
            app_launch_update_init(launch, APP_LAUNCH_UPDATE_DONE, (float64_t)session / 1000.0));
        return true;
    }
    if(!launch->playing && session >= APP_LAUNCH_GRACE_MS) {
        launch->playing = true;
        app_launch_update_post(app_launch_update_init(launch, APP_LAUNCH_UPDATE_PLAYING, 0.0));
    }
    if(launch->playing && session - launch->flushed_ms >= APP_LAUNCH_FLUSH_MS) {
        launch->flushed_ms = session;
        app_launch_update_post(
            app_launch_update_init(launch, APP_LAUNCH_UPDATE_FLUSH, (float64_t)session / 1000.0));
    }
    return false;
}

static plat_thread_result_t app_launches_thread(void* ctx) {
    app_launches_t* launches = ctx;
    while(!atomic_load(&launches->quit)) {
        plat_mutex_acquire(launches->mutex, PLAT_TIMEOUT_FOREVER);
        // Like Python, closely while starting and once a second after
        bool starting = false;
        const plat_time_ms_t now = plat_time_get_mono_ms();
        app_launch_ptr_list_it_t it;
        for(app_launch_ptr_list_it(it, launches->tracked); !app_launch_ptr_list_end_p(it);) {
            app_launch_t* launch = *app_launch_ptr_list_ref(it);
            if(app_launch_tick(launch, now)) {
                app_launch_ptr_list_remove(launches->tracked, it);
            } else {
                starting |= !launch->playing || !m_string_empty_p(launch->log);
                app_launch_ptr_list_next(it);
            }
        }
        const bool idle = app_launch_ptr_list_empty_p(launches->tracked);
        plat_mutex_release(launches->mutex);
        plat_semaphore_take(launches->wake, idle ? PLAT_TIMEOUT_FOREVER : (starting ? 250 : 1000));
    }
    SDL_CleanupTLS();
    return 0;
}

void app_launches_init(app_t* app) {
    app_launches_t* launches = malloc(sizeof(app_launches_t));
    launches->mutex = plat_mutex_alloc(PLAT_MUTEX_TYPE_NORMAL);
    launches->wake = plat_semaphore_alloc(INT32_MAX, 0);
    atomic_init(&launches->quit, false);
    atomic_init(&launches->pending, 0);
    app_launch_ptr_list_init(launches->tracked);
    app_launch_dict_init(launches->current);
    launches->thread = plat_thread_start(
        "launches",
        app_launches_thread,
        launches,
        APP_LAUNCH_THREAD_STACK);
    app->launches = launches;
    app_exe_missing_list_init(app->exes_missing);
#if PLAT_OS == PLAT_OS_WINDOWS
    app->open_util = "explorer";
#elif PLAT_OS == PLAT_OS_MACOS
    app->open_util = "open";
#else
    app->open_util = "xdg-open";
#endif
    app->display_wayland = false;
    app->display_wayland_decorations = false;
    wine_runner_array_init(app->wine_runners);
    app->wine_loaded = false;
    app->wine_refresh = NULL;
}

void app_launches_free(app_t* app) {
    app_launches_t* launches = app->launches;
    atomic_store(&launches->quit, true);
    plat_semaphore_give(launches->wake);
    plat_thread_join(launches->thread, NULL, PLAT_TIMEOUT_FOREVER);
    while(atomic_load(&launches->pending) > 0) {
        plat_run_tick();
    }

    // Python loses up to a minute of the running sessions, here they're saved
    const plat_time_ms_t now = plat_time_get_mono_ms();
    for each(app_launch_t**, launch, app_launch_ptr_list_t, launches->tracked) {
        app_launch_flush(app, *launch, (float64_t)(now - (*launch)->started) / 1000.0);
        app_launch_free(*launch);
    }
    app_launch_ptr_list_clear(launches->tracked);
    app_launch_dict_clear(launches->current);
    plat_semaphore_free(launches->wake);
    plat_mutex_free(launches->mutex);
    free(launches);
    app_exe_missing_list_clear(app->exes_missing);
    wine_runner_array_clear(app->wine_runners);
}

void app_launches_game_move(app_t* app, game_id_t old_id, game_id_t new_id) {
    app_launch_t** launch = app_launch_dict_get(app->launches->current, old_id);
    if(launch == NULL) return;
    app_launch_t* moved = *launch;
    app_launch_dict_erase(app->launches->current, old_id);
    moved->id = new_id;
    app_launch_dict_set_at(app->launches->current, new_id, moved);
}

// Python's _track_launch(), takes ownership of proc and log
static void app_launch_track(
    app_t* app,
    game_id_t id,
    plat_proc_t* proc,
    m_string_ptr log,
    m_string_ptr command) {
    app_launch_t* launch = malloc(sizeof(app_launch_t));
    launch->app = app;
    launch->id = id;
    launch->started = plat_time_get_mono_ms();
    launch->proc = proc;
    launch->flushed_ms = 0;
    launch->playing = false;
    m_string_init(launch->log);
    m_string_swap(launch->log, log);
    m_string_init(launch->command);
    m_string_swap(launch->command, command);
    launch->state = APP_LAUNCH_STARTING;
    launch->flushed = 0.0;
    PLAT_LOG_D(PFX, "Tracking game %d process %lld", id, (long long)plat_proc_pid(proc));
    // The older launch is still tracked until it's done, but no longer counts
    app_launch_dict_set_at(app->launches->current, id, launch);
    plat_mutex_acquire(app->launches->mutex, PLAT_TIMEOUT_FOREVER);
    app_launch_ptr_list_push_back(app->launches->tracked, launch);
    plat_mutex_release(app->launches->mutex);
    plat_semaphore_give(app->launches->wake);
}

app_launch_state_t app_game_launch_state(app_t* app, game_id_t id) {
    app_launch_t** launch = app_launch_dict_get(app->launches->current, id);
    return launch != NULL ? (*launch)->state : APP_LAUNCH_IDLE;
}

float64_t app_game_playtime(app_t* app, const game_t* game) {
    app_launch_t** launch = app_launch_dict_get(app->launches->current, game->id);
    if(launch == NULL) return game->playtime;
    const float64_t session = (float64_t)(plat_time_get_mono_ms() - (*launch)->started) / 1000.0;
    return game->playtime + MAX(session - (*launch)->flushed, 0.0);
}

static plat_proc_t* app_launch_spawn(
    m_string_list_ptr args,
    const char* cwd,
    const char* const* env,
    const char* output,
    bool quiet,
    m_string_ptr error) {
    const size_t count = m_string_list_size(args);
    const char** argv = malloc((count + 1) * sizeof(char*));
    size_t i = 0;
    for each(m_string_t*, arg, m_string_list_t, args) {
        argv[i++] = m_string_get_cstr(*arg);
    }
    argv[i] = NULL;
    plat_proc_t* proc = plat_proc_spawn(&(plat_proc_params_t){
        .argv = argv,
        .cwd = cwd,
        .env = env,
        .output = output,
        .quiet = quiet,
        .new_session = true,
    });
    if(proc == NULL) {
        m_string_printf(error, "%s: %s", argv[0], strerror(errno));
    }
    free(argv);
    return proc;
}

bool app_open_default(app_t* app, const char* what, const char* cwd, m_string_ptr error) {
    m_string_list_t args;
    m_string_list_init(args);
    m_string_set_cstr(*m_string_list_push_back_new(args), app->open_util);
    m_string_set_cstr(*m_string_list_push_back_new(args), what);
    plat_proc_t* proc = app_launch_spawn(args, cwd, NULL, NULL, true, error);
    m_string_list_clear(args);
    if(proc == NULL) return false;
    // Reaped in the background
    plat_proc_free(proc);
    return true;
}

void app_open_webpage(app_t* app, const char* url) {
    settings_t* settings = app->settings;
    browser_ptr browser = settings->browser;
    m_string_t error;
    m_string_init(error);
    const char* name;
    bool opened;
    // TODO: browser_html needs the F95zone session
    if(browser == NULL || browser->hash == BROWSER_HASH_INTEGRATED) {
        name = "the integrated browser";
        webview_params_t params = {
            .action = WEBVIEW_ACTION_OPEN,
            .url = url,
            .width = APP_WEBVIEW_BROWSER_WIDTH,
            .height = APP_WEBVIEW_BROWSER_HEIGHT,
            .buttons = true,
            .extension = true,
            .private_profile = settings->browser_private,
        };
        opened = app_webview_start(app, &params, true, NULL, NULL, error) != NULL;
    } else {
        m_string_list_t args;
        m_string_list_init(args);
        if(browser->hash == BROWSER_HASH_CUSTOM) {
            name = "your custom browser";
            game_exe_split_args(m_string_get_cstr(settings->browser_custom_arguments), args);
            m_string_list_push_front(args, settings->browser_custom_executable);
        } else {
            name = m_string_get_cstr(browser->name);
            m_string_list_set(
                args,
                settings->browser_private ? browser->args_private : browser->args_regular);
        }
        m_string_set_cstr(*m_string_list_push_back_new(args), url);
        plat_proc_t* proc = app_launch_spawn(args, NULL, NULL, NULL, true, error);
        m_string_list_clear(args);
        opened = proc != NULL;
        if(proc != NULL) plat_proc_free(proc);
    }
    if(!opened) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Open webpage error",
            "Something went wrong opening ");
        m_string_cat_printf(msgbox->message, "%s:\n%s", name, m_string_get_cstr(error));
        app_msgbox_push(app, msgbox);
    }
    m_string_clear(error);
}

typedef enum {
    APP_LAUNCH_RESULT_PROCESS,
    APP_LAUNCH_RESULT_OPENED,
    APP_LAUNCH_RESULT_WEBPAGE,
    APP_LAUNCH_RESULT_NOT_FOUND,
    APP_LAUNCH_RESULT_ERROR,
} app_launch_result_t;

typedef struct {
    app_t* app;
    game_id_t id;
    bool folder;
    m_string_t executable;
    m_string_t exe;
    m_string_t wrapper;
    // Whether the wrapper uses a Wine runner, found by the job when they weren't yet
    bool wine_wrapper;
    app_wine_scan_t* wine_scan;
    bool wayland;
    bool wayland_decorations;

    app_launch_result_t result;
    plat_proc_t* proc;
    m_string_t error;
    m_string_t webpage;
    m_string_t log;
    m_string_t command;
} app_launch_job_t;

// Like pathlib's as_uri()
static void app_launch_file_uri(const char* path, m_string_ptr out) {
    m_string_set(out, "file://");
    for(const uint8_t* c = (const uint8_t*)path; *c != '\0'; c++) {
        if(isascii(*c) && (isalnum(*c) || strchr("/_.-~", *c) != NULL)) {
            m_string_push_back(out, (char)*c);
        } else {
            m_string_cat_printf(out, "%%%02X", *c);
        }
    }
}

static bool app_launch_is_dir(const char* path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

static SDL_EnumerationResult app_launch_renpy_chmod(
    void* userdata,
    const char* dirname,
    const char* fname) {
    UNUSED(userdata);
    plat_path_t* path = plat_path_init(dirname);
    plat_path_join(path, fname);
    if(app_launch_is_dir(plat_path_cstr(path))) {
        SDL_EnumerateDirectory(plat_path_cstr(path), app_launch_renpy_chmod, NULL);
    } else if(plat_path_is_file(path)) {
        plat_path_make_executable(path);
    }
    plat_path_free(path);
    return SDL_ENUM_CONTINUE;
}

static SDL_EnumerationResult app_launch_renpy_libs(
    void* userdata,
    const char* dirname,
    const char* fname) {
    UNUSED(userdata);
    // lib/py?-*/**/*
    if(strlen(fname) >= 4 && strncmp(fname, "py", 2) == 0 && fname[3] == '-') {
        plat_path_t* path = plat_path_init(dirname);
        plat_path_join(path, fname);
        if(app_launch_is_dir(plat_path_cstr(path))) {
            SDL_EnumerateDirectory(plat_path_cstr(path), app_launch_renpy_chmod, NULL);
        }
        plat_path_free(path);
    }
    return SDL_ENUM_CONTINUE;
}

// Python's RenPy babysitting, true if it should be launched with X11
static bool app_launch_renpy(app_launch_job_t* launch, plat_path_t* dir) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "renpy");
    const bool renpy = plat_path_is_dir(path);
    plat_path_free(path);
    if(!renpy) return false;

    path = plat_path_dup(dir);
    plat_path_join(path, "lib");
    SDL_EnumerateDirectory(plat_path_cstr(path), app_launch_renpy_libs, NULL);
    plat_path_free(path);

    if(!launch->wayland) return false;
    // RenPy 7.6.0/8.1.0 and later store "version = " instead, and earlier ones have spotty Wayland
    // support. No RenPy release supports libdecor, so without the decoration protocol it would
    // have no decorations under native Wayland.
    bool force_x11 = !launch->wayland_decorations;
    path = plat_path_dup(dir);
    plat_path_join(path, "renpy/vc_version.py");
    m_string_t vc_version;
    m_string_init(vc_version);
    if(plat_path_is_file(path) && plat_path_read_text(path, vc_version)) {
        force_x11 |= m_string_search_cstr(vc_version, "vc_version = ") != M_STRING_FAILURE;
    }
    m_string_clear(vc_version);
    plat_path_free(path);
    return force_x11;
}

// Python's _open_folder()
static void app_launch_open_folder(app_launch_job_t* launch) {
    const char* exe = m_string_get_cstr(launch->exe);
    if(game_exe_is_uri(exe)) {
        launch->result = APP_LAUNCH_RESULT_OPENED;
        return;
    }
    plat_path_t* folder = plat_path_init(exe);
    if(!plat_path_is_dir(folder)) plat_path_parent(folder);
    if(!plat_path_is_dir(folder)) {
        launch->result = APP_LAUNCH_RESULT_NOT_FOUND;
    } else if(
        app_open_default(
            launch->app,
            plat_path_cstr(folder),
            plat_path_cstr(folder),
            launch->error)) {
        launch->result = APP_LAUNCH_RESULT_OPENED;
    } else {
        launch->result = APP_LAUNCH_RESULT_ERROR;
    }
    plat_path_free(folder);
}

static void app_launch_open(app_launch_job_t* launch, const char* what, const char* cwd) {
    launch->result = app_open_default(launch->app, what, cwd, launch->error) ?
                         APP_LAUNCH_RESULT_OPENED :
                         APP_LAUNCH_RESULT_ERROR;
}

// Python's _launch_exe()
static void app_launch_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_launch_job_t* launch = ctx;
    if(launch->folder) {
        app_launch_open_folder(launch);
        return;
    }

    const char* exe = m_string_get_cstr(launch->exe);
    const bool is_uri = game_exe_is_uri(exe);
    plat_path_t* path = plat_path_init(exe);
    plat_path_t* cwd = plat_path_dup(path);
    plat_path_parent(cwd);
    bool is_windows_exe = false;
    bool is_unix_exe = false;
    if(!is_uri && plat_path_is_file(path)) {
        uint8_t magic[8] = {0};
        FILE* file = plat_path_open(path, "rb");
        if(file != NULL) {
            const size_t read = fread(magic, 1, sizeof(magic), file);
            fclose(file);
            // .exe and .msi, shebang and ELF
            is_windows_exe = (read >= 2 &&
                              (memcmp(magic, "MZ", 2) == 0 || memcmp(magic, "ZM", 2) == 0)) ||
                             (read >= 8 &&
                              memcmp(magic, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8) == 0);
            is_unix_exe = read >= 2 && (memcmp(magic, "#!", 2) == 0 || (read >= 4 && memcmp(
                                                                                         magic,
                                                                                         "\x7F"
                                                                                         "ELF",
                                                                                         4) == 0));
        }
    }

    m_string_list_t args;
    m_string_list_init(args);
    // Wrappers come first, they might open the file, URI or folder in some user defined way
    if(launch->wine_scan != NULL) {
        app_wine_scan_run(launch->wine_scan);
        launch->wine_wrapper = app_wine_scan_match(
                                   launch->wine_scan,
                                   m_string_get_cstr(launch->wrapper)) != NULL;
    }
    if(launch->wine_wrapper && !is_windows_exe) {
        // Wine can only open Windows executables
        m_string_reset(launch->wrapper);
        launch->wine_wrapper = false;
    }
    if(launch->wine_wrapper) {
        wine_ensure_prefix(m_string_get_cstr(launch->wrapper));
        const char* tmp = getenv("TMPDIR");
        m_string_printf(
            launch->log,
            "%s/f95checker-launch-%016" PRIx64 ".log",
            tmp != NULL && tmp[0] != '\0' ? tmp : "/tmp",
            plat_random_make());
    }
    if(!m_string_empty_p(launch->wrapper)) {
        if(!game_exe_wrapper_args(m_string_get_cstr(launch->wrapper), exe, args)) {
            m_string_set(launch->error, "No closing quotation");
            launch->result = APP_LAUNCH_RESULT_ERROR;
        } else {
            game_exe_join_args(args, launch->command);
            // Output isn't hidden, it helps with troubleshooting like in Python
            launch->proc = app_launch_spawn(
                args,
                is_uri ? NULL : plat_path_cstr(cwd),
                NULL,
                m_string_empty_p(launch->log) ? NULL : m_string_get_cstr(launch->log),
                false,
                launch->error);
            launch->result = launch->proc != NULL ? APP_LAUNCH_RESULT_PROCESS :
                                                    APP_LAUNCH_RESULT_ERROR;
        }
    } else if(is_uri) {
        if(strncmp(exe, "http://", 7) == 0 || strncmp(exe, "https://", 8) == 0) {
            m_string_set(launch->webpage, exe);
            launch->result = APP_LAUNCH_RESULT_WEBPAGE;
        } else {
            app_launch_open(launch, exe, NULL);
        }
    } else if(
        PLAT_OS == PLAT_OS_MACOS && strcmp(plat_path_extension(path), ".app") == 0 &&
        plat_path_is_dir(path)) {
        app_launch_open(launch, exe, NULL);
    } else if(!plat_path_is_file(path)) {
        launch->result = APP_LAUNCH_RESULT_NOT_FOUND;
    } else if(strcmp(plat_path_extension(path), ".html") == 0) {
        app_launch_file_uri(exe, launch->webpage);
        launch->result = APP_LAUNCH_RESULT_WEBPAGE;
    } else {
        bool exe_flag = plat_path_is_executable(path);
        const char* env[4] = {NULL};
        if(PLAT_OS != PLAT_OS_WINDOWS) {
            if((is_unix_exe || is_windows_exe) && !exe_flag) {
                exe_flag = plat_path_make_executable(path);
            }
            if(app_launch_renpy(launch, cwd)) {
                env[0] = "XDG_SESSION_TYPE=x11";
                env[1] = "SDL_VIDEODRIVER=x11";
                env[2] = "QT_QPA_PLATFORM=xcb";
            }
        } else {
            exe_flag = is_windows_exe;
        }
        if((is_unix_exe || is_windows_exe) && exe_flag) {
            m_string_set(*m_string_list_push_back_new(args), exe);
            launch->proc = app_launch_spawn(
                args,
                plat_path_cstr(cwd),
                env,
                NULL,
                false,
                launch->error);
            launch->result = launch->proc != NULL ? APP_LAUNCH_RESULT_PROCESS :
                                                    APP_LAUNCH_RESULT_ERROR;
        } else {
            app_launch_open(launch, exe, plat_path_cstr(cwd));
        }
    }
    m_string_list_clear(args);
    plat_path_free(cwd);
    plat_path_free(path);
}

static void app_launch_job_free(app_launch_job_t* launch) {
    if(launch->proc != NULL) plat_proc_free(launch->proc);
    if(launch->wine_scan != NULL) app_wine_scan_free(launch->wine_scan);
    if(!m_string_empty_p(launch->log)) remove(m_string_get_cstr(launch->log));
    m_string_clear(launch->executable);
    m_string_clear(launch->exe);
    m_string_clear(launch->wrapper);
    m_string_clear(launch->error);
    m_string_clear(launch->webpage);
    m_string_clear(launch->log);
    m_string_clear(launch->command);
    free(launch);
}

// Python's _launch_game_exe() and _open_game_folder_exe()
static void app_launch_done(void* ctx, bool cancelled) {
    app_launch_job_t* launch = ctx;
    app_t* app = launch->app;
    atomic_fetch_sub(&app->launches->pending, 1);
    game_ptr* game = game_ptr_dict_get(app->games, launch->id);
    if(launch->wine_scan != NULL && !cancelled && !app->wine_loaded) {
        app_wine_scan_apply(launch->wine_scan);
    }
    if(cancelled || game == NULL) {
        app_launch_job_free(launch);
        return;
    }

    switch(launch->result) {
    case APP_LAUNCH_RESULT_PROCESS:
        app_launch_track(app, launch->id, launch->proc, launch->log, launch->command);
        launch->proc = NULL;
        break;
    case APP_LAUNCH_RESULT_WEBPAGE:
        app_open_webpage(app, m_string_get_cstr(launch->webpage));
        break;
    case APP_LAUNCH_RESULT_OPENED:
        break;
    case APP_LAUNCH_RESULT_NOT_FOUND: {
        // M*LIB's emplace_back pushes to the front of DUALF lists
        app_exe_missing_t* missing = app_exe_missing_list_push_back_new(app->exes_missing);
        (*missing)->id = launch->id;
        m_string_set((*missing)->executable, launch->executable);
        (*missing)->folder = launch->folder;
        break;
    }
    case APP_LAUNCH_RESULT_ERROR: {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            launch->folder ? "Open folder error" : "Game launch error",
            launch->folder ? "Something went wrong opening the folder for " :
                             "Something went wrong launching ");
        m_string_cat_printf(
            msgbox->message,
            "%s:\n%s",
            m_string_get_cstr(launch->executable),
            m_string_get_cstr(launch->error));
        app_msgbox_push(app, msgbox);
        break;
    }
    }

    const bool launched = !launch->folder && launch->result != APP_LAUNCH_RESULT_NOT_FOUND &&
                          launch->result != APP_LAUNCH_RESULT_ERROR;
    if(launched) {
        (*game)->last_launched = time(NULL);
        app_game_changed(app, *game, DB_GAMES_COLUMN_last_launched);
        m_string_t name;
        m_string_init(name);
        game_exe_launched_name(m_string_get_cstr(launch->executable), app_exe_base(app), name);
        m_string_list_t arguments;
        m_string_list_init(arguments);
        m_string_printf(*m_string_list_push_back_new(arguments), "\"%s\"", m_string_get_cstr(name));
        app_game_add_timeline_event(app, *game, GAME_TIMELINE_EVENT_LAUNCHED, arguments);
        m_string_list_clear(arguments);
        m_string_clear(name);
    }
    app_launch_job_free(launch);
}

static void app_launch_submit(app_t* app, game_t* game, const char* executable, bool folder) {
    app_game_exes_validate(app, game);
    app_launch_job_t* launch = malloc(sizeof(app_launch_job_t));
    launch->app = app;
    launch->id = game->id;
    launch->folder = folder;
    m_string_init_set(launch->executable, executable);
    m_string_init(launch->exe);
    game_exe_resolve(executable, app_exe_base(app), launch->exe);
    m_string_init(launch->wrapper);
    if(!folder) {
        game_exe_wrapper(game, app->settings->default_launch_wrapper[PLAT_OS], launch->wrapper);
    }
    launch->wine_wrapper = false;
    launch->wine_scan = NULL;
    if(!m_string_empty_p(launch->wrapper) && wine_is_supported()) {
        if(app->wine_loaded) {
            launch->wine_wrapper = wine_match_runner(
                                       app->wine_runners,
                                       m_string_get_cstr(launch->wrapper)) != NULL;
        } else {
            launch->wine_scan = app_wine_scan_init(app);
        }
    }
    launch->wayland = app->display_wayland;
    launch->wayland_decorations = app->display_wayland_decorations;
    launch->result = APP_LAUNCH_RESULT_ERROR;
    launch->proc = NULL;
    m_string_init(launch->error);
    m_string_init(launch->webpage);
    m_string_init(launch->log);
    m_string_init(launch->command);
    PLAT_LOG_D(
        PFX,
        "%s game %d '%s'",
        folder ? "Opening folder of" : "Launching",
        game->id,
        executable);
    atomic_fetch_add(&app->launches->pending, 1);
    jobs_submit(app->jobs, app_launch_work, app_launch_done, launch);
}

void app_game_launch(app_t* app, game_t* game, const char* executable) {
    app_launch_submit(app, game, executable, false);
}

void app_game_open_folder(app_t* app, game_t* game, const char* executable) {
    app_launch_submit(app, game, executable, true);
}
