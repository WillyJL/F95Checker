#include "_app.h"

#define PFX "Wine"

struct app_wine_scan_t {
    app_t* app;
    wine_discover_params_t params;
    m_string_t home;
    m_string_t data_home;
    m_string_t path;
    m_string_list_t extra_dirs;
    wine_runner_array_t runners;
};

app_wine_scan_t* app_wine_scan_init(app_t* app) {
    app_wine_scan_t* scan = malloc(sizeof(app_wine_scan_t));
    scan->app = app;
    plat_path_t* home = app_home_dir();
    m_string_init_set(scan->home, plat_path_cstr(home));
    plat_path_free(home);
    const char* data_home = getenv("XDG_DATA_HOME");
    m_string_init_set(scan->data_home, data_home != NULL ? data_home : "");
    const char* path = getenv("PATH");
    m_string_init_set(scan->path, path != NULL ? path : "");
    m_string_list_init_set(scan->extra_dirs, app->settings->wine_extra_runners_dirs[PLAT_OS]);
    wine_runner_array_init(scan->runners);
    scan->params = (wine_discover_params_t){
        .home = m_string_get_cstr(scan->home),
        .data_home = m_string_get_cstr(scan->data_home),
        .path = path != NULL ? m_string_get_cstr(scan->path) : NULL,
        .extra_dirs = scan->extra_dirs,
    };
    return scan;
}

void app_wine_scan_run(app_wine_scan_t* scan) {
    wine_discover(&scan->params, scan->runners);
}

void app_wine_scan_apply(app_wine_scan_t* scan) {
    app_t* app = scan->app;
    wine_runner_array_swap(app->wine_runners, scan->runners);
    app->wine_loaded = true;
    PLAT_LOG_D(PFX, "Found %zu runners", wine_runner_array_size(app->wine_runners));
}

void app_wine_scan_free(app_wine_scan_t* scan) {
    m_string_clear(scan->home);
    m_string_clear(scan->data_home);
    m_string_clear(scan->path);
    m_string_list_clear(scan->extra_dirs);
    wine_runner_array_clear(scan->runners);
    free(scan);
}

static void app_wine_refresh_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_wine_scan_run(ctx);
}

static void app_wine_refresh_done(void* ctx, bool cancelled) {
    app_wine_scan_t* scan = ctx;
    app_t* app = scan->app;
    app->wine_refresh = NULL;
    if(!cancelled) app_wine_scan_apply(scan);
    app_wine_scan_free(scan);
}

void app_wine_refresh(app_t* app) {
    if(!wine_is_supported() || app->wine_refresh != NULL) return;
    app_wine_scan_t* scan = app_wine_scan_init(app);
    app->wine_refresh = jobs_submit(app->jobs, app_wine_refresh_work, app_wine_refresh_done, scan);
}

void app_wine_prefix_root(app_t* app, m_string_ptr out) {
    plat_path_t* configured = app->settings->wine_prefixes_dir[PLAT_OS];
    wine_prefix_root(
        configured != NULL ? plat_path_cstr(configured) : NULL,
        plat_path_cstr(app->data_dir),
        out);
}

void app_wine_wrapper(app_t* app, const wine_runner_t* runner, const char* name, m_string_ptr out) {
    m_string_t root;
    m_string_init(root);
    app_wine_prefix_root(app, root);
    m_string_t prefix;
    m_string_init(prefix);
    wine_prefix_for(m_string_get_cstr(root), name, prefix);
    plat_path_t* home = app_home_dir();
    wine_build_wrapper(
        m_string_get_cstr((*runner)->path),
        m_string_get_cstr(prefix),
        plat_path_cstr(home),
        out);
    plat_path_free(home);
    m_string_clear(prefix);
    m_string_clear(root);
}

const char* app_wine_scan_match(app_wine_scan_t* scan, const char* wrapper) {
    return wine_match_runner(scan->runners, wrapper);
}
