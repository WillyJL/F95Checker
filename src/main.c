#include "app/app.h"
#include "gui/gui.h"

#include <argtable3.h>

#define PFX PLAT_APP_NAME

#define MAIN_DEF_LOG_LEVEL (PLAT_LOG_LEVEL_INFO)

static const char* const main_log_level_names[_PLAT_LOG_LEVEL_MAX] = {
    [PLAT_LOG_LEVEL_NONE] = "none",
    [PLAT_LOG_LEVEL_ERROR] = "error",
    [PLAT_LOG_LEVEL_WARN] = "warn",
    [PLAT_LOG_LEVEL_INFO] = "info",
    [PLAT_LOG_LEVEL_DEBUG] = "debug",
    [PLAT_LOG_LEVEL_TRACE] = "trace",
};

static void main_print_usage(FILE* stream, void** argtable, const char* argv0) {
    fprintf(stream, "Usage: %s", argv0);
    arg_print_syntax(stream, argtable, "\n");
    arg_print_glossary(stream, argtable, "  %-25s %s\n");
}

// Returns false if the app should exit with exit_code instead of starting
static bool main_parse_args(int argc, char** argv, int* exit_code) {
    struct arg_lit* help = arg_lit0("h", "help", "show this help and exit");
    struct arg_str* log_level = arg_str0(
        NULL,
        "log-level",
        "<level>",
        "none, error, warn, info, debug or trace (default: info)");
    struct arg_end* end = arg_end(10);
    void* argtable[] = {help, log_level, end};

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
    if(!main_parse_args(argc, argv, &exit_code)) {
        return exit_code;
    }

    plat_init();
    PLAT_LOG_I(PFX, "v" PLAT_APP_VERSION " starting...");
    const plat_time_ms_t init_start = plat_time_get_mono_ms();

    plat_path_t* data_dir = app_default_data_dir();
    plat_path_lock_t* lock = app_lock(data_dir);
    if(lock == NULL) {
        // TODO: show the window of the running one through RPC like Python
        PLAT_LOG_I(PFX, "Already running");
        plat_path_free(data_dir);
        return 0;
    }
    app_t* app = app_init(data_dir);
    plat_path_free(data_dir);
    if(app == NULL) {
        plat_path_unlock(lock);
        return 1;
    }

    gui_t* gui = gui_init(app);
    if(gui == NULL) {
        app_free(app);
        plat_path_unlock(lock);
        return 1;
    }

    // Draw first frame while hidden to avoid flashbang
    gui_tick(gui);
    if(!gui->background_mode) {
        SDL_ShowWindow(gui->window);
    }

    PLAT_LOG_I(
        PFX,
        "v" PLAT_APP_VERSION " started in %lld ms",
        (long long)(plat_time_get_mono_ms() - init_start));

    while(!gui_should_close(gui)) {
        gui_tick(gui);
    }

    gui_free(gui);
    app_free(app);
    plat_path_unlock(lock);
    return 0;
}
