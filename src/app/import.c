#include "_app.h"

#define PFX "Import"

typedef struct {
    app_t* app;
    m_string_t path;
    bool bookmarks;
    f95zone_thread_match_array_t threads;
} app_import_job_t;

static void app_import_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_import_job_t* import = ctx;
    plat_path_t* path = plat_path_init(m_string_get_cstr(import->path));
    m_bstring_t data;
    m_bstring_init(data);
    if(plat_path_read_bytes(path, data)) {
        const size_t size = m_bstring_size(data);
        if(import->bookmarks) {
            f95zone_extract_bookmarks(m_bstring_view(data, 0, size), size, import->threads);
        } else {
            m_string_t text;
            m_string_init(text);
            m_string_set_cstrn(text, (const char*)m_bstring_view(data, 0, size), size);
            f95zone_extract_url_shortcut(m_string_get_cstr(text), import->threads);
            m_string_clear(text);
        }
    }
    m_bstring_clear(data);
    plat_path_free(path);
}

static void app_import_done(void* ctx, bool cancelled) {
    app_import_job_t* import = ctx;
    app_t* app = import->app;
    if(cancelled) {
        // Nothing to do
    } else if(f95zone_thread_match_array_empty_p(import->threads)) {
        app_msgbox_push(
            app,
            import->bookmarks ?
                msgbox_init(
                    MSGBOX_LEVEL_WARN,
                    "No threads",
                    "This bookmark file contains no valid threads to import!") :
                msgbox_init(
                    MSGBOX_LEVEL_WARN,
                    "Invalid shortcut",
                    "This shortcut file does not point to a valid thread to import!"));
    } else {
        PLAT_LOG_D(
            PFX,
            "Found %zu threads in '%s'",
            f95zone_thread_match_array_size(import->threads),
            m_string_get_cstr(import->path));
        // M*LIB's emplace_back pushes to the front of DUALF lists
        app_import_t* queued = app_import_list_push_back_new(app->imports);
        f95zone_thread_match_array_swap((*queued)->threads, import->threads);
        (*queued)->force_summary = import->bookmarks;
    }
    f95zone_thread_match_array_clear(import->threads);
    m_string_clear(import->path);
    free(import);
}

static void app_import(app_t* app, const char* path, bool bookmarks) {
    app_import_job_t* import = malloc(sizeof(app_import_job_t));
    import->app = app;
    m_string_init_set(import->path, path);
    import->bookmarks = bookmarks;
    f95zone_thread_match_array_init(import->threads);
    jobs_submit(app->jobs, app_import_work, app_import_done, import);
}

void app_import_bookmarks(app_t* app, const char* path) {
    app_import(app, path, true);
}

void app_import_url_shortcut(app_t* app, const char* path) {
    app_import(app, path, false);
}
