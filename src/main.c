#include "app/app.h"
#include "gui/gui.h"

#include <argtable3.h>
#include <plat/_plat_app.h>
#if PLAT_OS == PLAT_OS_MACOS
#include <pthread.h>
#endif

#define PFX PLAT_APP_NAME

#define MAIN_DEF_LOG_LEVEL (PLAT_LOG_LEVEL_INFO)

#define MAIN_VERSION_INFO PLAT_APP_VERSION " (" PLAT_APP_BUILD_INFO ", " PLAT_OS_NAME ")"

static const char* const main_log_level_names[_PLAT_LOG_LEVEL_MAX] = {
    [PLAT_LOG_LEVEL_NONE] = "none",
    [PLAT_LOG_LEVEL_ERROR] = "error",
    [PLAT_LOG_LEVEL_WARN] = "warn",
    [PLAT_LOG_LEVEL_INFO] = "info",
    [PLAT_LOG_LEVEL_DEBUG] = "debug",
    [PLAT_LOG_LEVEL_TRACE] = "trace",
};

static void main_crash_handler(const char* message) {
#if PLAT_OS == PLAT_OS_MACOS
    // Cocoa waits for the main thread to show it, which may never come back to its run loop
    if(!pthread_main_np()) {
        return;
    }
#endif
    char text[4096];
    snprintf(text, sizeof(text), PLAT_APP_NAME " crashed, please report this:\n\n%s", message);
    if(!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, PLAT_APP_NAME " crashed", text, NULL)) {
        PLAT_LOG_E(PFX, "SDL_ShowSimpleMessageBox(): %s", SDL_GetError());
    }
}

// Without a window, so it's seen on all platforms and also when the window is what failed
static void main_show_error(m_string_ptr error) {
    if(!SDL_ShowSimpleMessageBox(
           SDL_MESSAGEBOX_ERROR,
           PLAT_APP_NAME " couldn't start",
           m_string_get_cstr(error),
           NULL)) {
        PLAT_LOG_E(
            PFX,
            "SDL_ShowSimpleMessageBox(): %s: %s",
            SDL_GetError(),
            m_string_get_cstr(error));
    }
}

static void main_print_usage(FILE* stream, void** argtable, const char* argv0) {
    fprintf(stream, "Usage: %s", argv0);
    arg_print_syntax(stream, argtable, "\n");
    arg_print_glossary(stream, argtable, "  %-25s %s\n");
}

// Returns false if the app should exit with exit_code instead of starting
static bool main_parse_args(
    int argc,
    char** argv,
    int* exit_code,
    uint16_t* rpc_port,
    const char** python_lock) {
    struct arg_lit* help = arg_lit0("h", "help", "show this help and exit");
    struct arg_str* log_level = arg_str0(
        NULL,
        "log-level",
        "<level>",
        "none, error, warn, info, debug or trace (default: info)");
    struct arg_int* rpc_port_arg = arg_int0(
        NULL,
        "rpc-port",
        "<port>",
        "port for the browser extensions, 0 picks a free one (default: 57095)");
    struct arg_lit* no_python_lock = arg_lit0(
        NULL,
        "no-python-lock",
        "don't take the Python version's lock, which is one per machine");
    struct arg_end* end = arg_end(10);
    void* argtable[] = {help, log_level, rpc_port_arg, no_python_lock, end};

    bool ok = arg_nullcheck(argtable) == 0;
    plat_assert(ok);

    const int32_t errors = arg_parse(argc, argv, argtable);
    if(help->count > 0) {
        main_print_usage(stdout, argtable, argv[0]);
        arg_freetable(argtable, ARRAY_LEN(argtable));
        *exit_code = 0;
        return false;
    }

    if(errors > 0) {
        arg_print_errors(stderr, end, argv[0]);
        ok = false;
    }

    plat_log_level_t level = MAIN_DEF_LOG_LEVEL;
    if(ok && log_level->count > 0) {
        level = _PLAT_LOG_LEVEL_MAX;
        for(plat_log_level_t i = 0; i < _PLAT_LOG_LEVEL_MAX; i++) {
            if(strcasecmp(log_level->sval[0], main_log_level_names[i]) == 0) {
                level = i;
                break;
            }
        }
        if(level == _PLAT_LOG_LEVEL_MAX) {
            fprintf(stderr, "%s: invalid log level '%s'\n", argv[0], log_level->sval[0]);
            ok = false;
        }
    }

    if(ok && rpc_port_arg->count > 0) {
        if(rpc_port_arg->ival[0] < 0 || rpc_port_arg->ival[0] > UINT16_MAX) {
            fprintf(stderr, "%s: invalid rpc port %d\n", argv[0], rpc_port_arg->ival[0]);
            ok = false;
        } else {
            *rpc_port = (uint16_t)rpc_port_arg->ival[0];
        }
    }

    if(ok && no_python_lock->count > 0) {
        *python_lock = NULL;
    }

    if(ok) {
        plat_log_set_level(level);
    } else {
        main_print_usage(stderr, argtable, argv[0]);
        *exit_code = 2;
    }

    arg_freetable(argtable, ARRAY_LEN(argtable));
    return ok;
}

int main(int argc, char** argv) {
    int exit_code;
    uint16_t rpc_port = APP_RPC_PORT;
    const char* python_lock = APP_LOCK_PYTHON;
    if(!main_parse_args(argc, argv, &exit_code, &rpc_port, &python_lock)) {
        return exit_code;
    }

    plat_init();
    plat_crash_set_handler(main_crash_handler);
    PLAT_LOG_I(PFX, MAIN_VERSION_INFO " starting...");
    const plat_time_ms_t init_start = plat_time_get_mono_ms();

    m_string_t error;
    m_string_init(error);
    plat_path_t* data_dir = app_default_data_dir(error);
    if(data_dir == NULL) {
        main_show_error(error);
        m_string_clear(error);
        return 1;
    }
    app_lock_t* lock = app_lock(data_dir, python_lock, error);
    if(lock == NULL) {
        plat_path_free(data_dir);
        if(!m_string_empty_p(error)) {
            main_show_error(error);
            m_string_clear(error);
            return 1;
        }
        m_string_clear(error);
        // Like Python, it may have RPC disabled or not be done starting
        const bool shown = rpc_port != 0 && rpc_post_local(rpc_port, "/window/show");
        PLAT_LOG_I(PFX, "Already running%s", shown ? ", showed its window" : "");
        return 0;
    }
    app_t* app = app_init(data_dir, error);
    plat_path_free(data_dir);
    if(app == NULL) {
        if(!m_string_empty_p(error)) {
            main_show_error(error);
        }
        m_string_clear(error);
        app_unlock(lock);
        return 1;
    }

    gui_t* gui = gui_init(app, error);
    if(gui == NULL) {
        main_show_error(error);
        m_string_clear(error);
        app_free(app);
        app_unlock(lock);
        return 1;
    }
    m_string_clear(error);
    app->rpc_port = rpc_port;
    app_rpc_update(app);

    // Python draws the first frame while hidden to avoid a flash, but SDL_GPU has no swapchain for
    // hidden windows, so the loop draws it right after. Wayland only maps windows with a frame.
    if(!gui->background_mode) {
        SDL_ShowWindow(gui->window);
    }

    PLAT_LOG_I(
        PFX,
        MAIN_VERSION_INFO " started in %lld ms",
        (long long)(plat_time_get_mono_ms() - init_start));

    while(!gui_should_close(gui)) {
        gui_tick(gui);
    }

    gui_free(gui);
    app_free(app);
    app_unlock(lock);
    return 0;
}
