#include "_app.h"

#if PLAT_OS != PLAT_OS_WINDOWS
#include <pwd.h>
#include <unistd.h>
#endif

#define PFX "App"

#if PLAT_OS == PLAT_OS_WINDOWS
#define APP_NO_HOME_WHY "USERPROFILE isn't set."
#else
#define APP_NO_HOME_WHY "HOME isn't set and the user has none."
#endif

// More are started while busy, image loads and long DDL jobs alike start right away
#define APP_JOBS_THREADS_MIN (2)
#define APP_JOBS_THREADS_MAX (64)
#define APP_JOBS_IDLE_MS     (30 * 1000)

// Unlike Python, an empty variable counts as unset instead of meaning the current dir
plat_path_t* app_home_dir() {
#if PLAT_OS == PLAT_OS_WINDOWS
    const char* home = getenv("USERPROFILE");
    if(home != NULL && home[0] != '\0') {
        return plat_path_init(home);
    }
    const char* drive = getenv("HOMEDRIVE");
    const char* path = getenv("HOMEPATH");
    if(path == NULL || path[0] == '\0') {
        return plat_path_init("");
    }
    plat_path_t* joined = plat_path_init(drive != NULL ? drive : "");
    plat_path_join(joined, path);
    return joined;
#else
    const char* home = getenv("HOME");
    if(home != NULL && home[0] != '\0') {
        return plat_path_init(home);
    }
    struct passwd pw;
    struct passwd* found = NULL;
    char buf[4096];
    if(getpwuid_r(getuid(), &pw, buf, sizeof(buf), &found) == 0 && found != NULL &&
       found->pw_dir != NULL) {
        return plat_path_init(found->pw_dir);
    }
    return plat_path_init("");
#endif
}

plat_path_t* app_default_data_dir(m_string_ptr error) {
    return app_data_dir_in(app_home_dir(), error);
}

plat_path_t* app_data_dir_in(plat_path_t* home, m_string_ptr error) {
    if(plat_path_cstr(home)[0] == '\0') {
        m_string_set_cstr(
            error,
            "Can't find the home folder to keep the data in, " APP_NO_HOME_WHY);
        plat_path_free(home);
        return NULL;
    }
    plat_path_t* path = home;
#if PLAT_OS == PLAT_OS_WINDOWS
    plat_path_join(path, "AppData/Roaming/f95checker");
#elif PLAT_OS == PLAT_OS_LINUX
    plat_path_join(path, ".config/f95checker");
#elif PLAT_OS == PLAT_OS_MACOS
    plat_path_join(path, "Library/Application Support/f95checker");
#endif
    return path;
}

plat_path_t* app_default_downloads_dir() {
    plat_path_t* path = app_home_dir();
    plat_path_join(path, "Downloads");
    return path;
}

struct app_lock_t {
    plat_path_lock_t* data;
    plat_path_lock_t* python;
};

app_lock_t* app_lock(plat_path_t* data_dir, const char* python_lock, m_string_ptr error) {
    if(!plat_path_mkdir(data_dir, true)) {
        m_string_printf(
            error,
            "Can't create the data folder at %s, check that it can be written to.",
            plat_path_cstr(data_dir));
        return NULL;
    }
    plat_path_t* path = plat_path_dup(data_dir);
    plat_path_join(path, APP_LOCK_NAME);
    bool held;
    plat_path_lock_t* data_lock = plat_path_lock(path, &held);
    if(data_lock == NULL && !held) {
        m_string_printf(
            error,
            "Can't lock %s, check that the data folder can be written to.",
            plat_path_cstr(path));
    }
    plat_path_free(path);
    if(data_lock == NULL) return NULL;

    plat_path_lock_t* python = NULL;
    if(python_lock != NULL) {
        path = plat_path_init(python_lock);
        python = plat_path_lock(path, &held);
        plat_path_free(path);
        if(python == NULL && held) {
            PLAT_LOG_I(PFX, "Python version is running");
            plat_path_unlock(data_lock);
            return NULL;
        }
        // Another user's, as it's shared by all of them, and their Python uses another db anyway
        if(python == NULL) PLAT_LOG_W(PFX, "Can't take Python's lock %s, skipped", python_lock);
    }

    app_lock_t* lock = malloc(sizeof(app_lock_t));
    *lock = (app_lock_t){.data = data_lock, .python = python};
    return lock;
}

void app_unlock(app_lock_t* lock) {
    if(lock->python != NULL) plat_path_unlock(lock->python);
    plat_path_unlock(lock->data);
    free(lock);
}

// Changes to the data from older versions, before it's loaded. Columns are added and removed by the
// db itself, as Python drops the ones it doesn't know if it opens the db again.
static void app_db_upgrade(db_t* db) {
    const uint32_t version = db_version(db);
    if(version >= APP_DB_VERSION) return;
    PLAT_LOG_I(PFX, "Upgrading DB data from version %" PRIu32 " to %d", version, APP_DB_VERSION);
    if(version < 1) {
        // Images load very differently and rendering is much faster than in Python, so the
        // settings tuned for it are reset to the new defaults
        static const db_settings_column_t columns[] = {
            DB_SETTINGS_COLUMN_vsync,
            DB_SETTINGS_COLUMN_previews_enabled,
            DB_SETTINGS_COLUMN_unload_offscreen_images,
            DB_SETTINGS_COLUMN_preload_nearby_images,
            DB_SETTINGS_COLUMN_tex_compress,
            DB_SETTINGS_COLUMN_tex_compress_covers,
            DB_SETTINGS_COLUMN_tex_compress_previews,
            DB_SETTINGS_COLUMN_tex_compress_replace,
            DB_SETTINGS_COLUMN_anim_compress_covers,
            DB_SETTINGS_COLUMN_anim_compress_previews,
            DB_SETTINGS_COLUMN_image_io_threads,
            DB_SETTINGS_COLUMN_image_decode_threads,
            DB_SETTINGS_COLUMN_image_decode_gif_max,
        };
        db_reset_settings(db, columns, ARRAY_LEN(columns));
    }
    db_set_version(db, APP_DB_VERSION);
}

app_t* app_init(plat_path_t* data_dir, m_string_ptr error) {
    PLAT_LOG_D(PFX, "Initializing...");
    app_t* app = malloc(sizeof(app_t));

    browser_list_init(app->browsers);
    browser_discover_installed(app->browsers);

    m_string_t db_error;
    m_string_init(db_error);
    app->db = db_init(data_dir, APP_DB_VERSION, db_error);
    if(error != NULL) {
        m_string_set(error, db_error);
    }
    m_string_clear(db_error);
    if(app->db == NULL) {
        browser_list_clear(app->browsers);
        free(app);
        return NULL;
    }
    app_db_upgrade(app->db);
    app->data_dir = plat_path_dup(data_dir);

    tab_list_init(app->tabs);
    db_load_tabs(app->db, app->tabs);
    app_tabs_update_positions(app);

    label_list_init(app->labels);
    db_load_labels(app->db, app->labels);
    app_labels_update_positions(app);

    app->settings = settings_init();
    db_load_settings(app->db, app->settings, app->browsers, app->tabs);

    game_ptr_dict_init(app->games);
    db_load_games(app->db, app->games, app->labels, app->tabs);
    settings_after_games_load(app->settings, app->games);
    app_games_exes_validate(app);

    cookie_dict_init(app->cookies);
    db_load_cookies(app->db, app->cookies);

    msgbox_ptr_list_init(app->msgboxes);
    app_import_list_init(app->imports);
    app_window_request_list_init(app->window_requests);
    app->rpc = NULL;
    app->rpc_port = APP_RPC_PORT;
    app->notify_bus = NULL;
    app_webviews_init(app);
    app_downloads_init(app);
    app->temp_files = false;
    app_launches_init(app);
    app_autostart_init(app);

    app->games_generation = 0;

    app->jobs = jobs_init(APP_JOBS_THREADS_MIN, APP_JOBS_THREADS_MAX, APP_JOBS_IDLE_MS);
    app->net = net_init();
    app_net_configure(app);
    app_f95zone_init(app);
    app_search_init(app);
    app_ddl_init(app);
    app_rpdl_init(app);
    app_refresh_init(app);
    app_images_init(app);
    return app;
}

void app_free(app_t* app) {
    PLAT_LOG_D(PFX, "Freeing...");
    if(app->rpc != NULL) rpc_free(app->rpc);
    app_webviews_free(app);
    app_f95zone_stop(app);
    // Finishing requests and jobs can still use the rest of the app
    net_free(app->net);
    jobs_free(app->jobs);
    app_f95zone_free(app);
    app_search_free(app);
    app_ddl_free(app);
    app_rpdl_free(app);
    app_downloads_free(app);
    app_launches_free(app);
    app_temp_files_cleanup(app);
    app_autostart_free(app);
    app_refresh_free(app);
    app_images_free(app);

    for each(msgbox_t**, msgbox, msgbox_ptr_list_t, app->msgboxes) {
        msgbox_free(*msgbox);
    }
    msgbox_ptr_list_clear(app->msgboxes);
    app_import_list_clear(app->imports);
    app_window_request_list_clear(app->window_requests);

    db_free(app->db);

    cookie_dict_clear(app->cookies);

    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        game_free(pair->value);
    }
    game_ptr_dict_clear(app->games);

    settings_free(app->settings);

    label_list_clear(app->labels);

    tab_list_clear(app->tabs);

    browser_list_clear(app->browsers);

    plat_path_free(app->data_dir);

    free(app);
}

void app_query_escape(const char* text, m_string_ptr out) {
    for(const char* c = text; *c != '\0'; c++) {
        if(isalnum((uint8_t)*c) || strchr("-._~", *c) != NULL) {
            m_string_push_back(out, *c);
        } else {
            m_string_cat_printf(out, "%%%02X", (uint8_t)*c);
        }
    }
}
