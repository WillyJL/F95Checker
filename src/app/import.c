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

// Python has no limit, this stops pages that would never run out
#define APP_IMPORT_F95ZONE_MAX_PAGES 1000

typedef struct {
    bool bookmarks;
    // Of the lists for watched threads or bookmarks
    size_t list;
    int32_t page;
    f95zone_thread_match_array_t threads;
} app_import_f95zone_t;

typedef struct {
    const char* path;
    f95zone_list_t type;
} app_import_f95zone_list_t;

static const app_import_f95zone_list_t app_import_f95zone_watched[] = {
    {"/watched/threads?tab=new&src=watched&hide_seen=0&page=%d", F95ZONE_LIST_NEW},
    {"/watched/threads?tab=games&unread=0&page=%d", F95ZONE_LIST_WATCHED},
    {"/watched/threads?tab=other&unread=0&page=%d", F95ZONE_LIST_WATCHED},
};

static const app_import_f95zone_list_t app_import_f95zone_bookmarks[] = {
    {"/watched/threads?tab=new&src=bookmarked&hide_seen=0&page=%d", F95ZONE_LIST_NEW},
    {"/watched/threads?tab=bookmarks&page=%d", F95ZONE_LIST_BOOKMARKS},
};

static const app_import_f95zone_list_t* app_import_f95zone_lists(
    const app_import_f95zone_t* import,
    size_t* count) {
    if(import->bookmarks) {
        *count = ARRAY_LEN(app_import_f95zone_bookmarks);
        return app_import_f95zone_bookmarks;
    }
    *count = ARRAY_LEN(app_import_f95zone_watched);
    return app_import_f95zone_watched;
}

static void app_import_f95zone_end(app_t* app, app_import_f95zone_t* import, msgbox_t* msgbox) {
    if(msgbox != NULL) {
        app_msgbox_push(app, msgbox);
        app->refresh.failed = true;
    }
    f95zone_thread_match_array_clear(import->threads);
    free(import);
    app_refresh_end(app);
}

static void app_import_f95zone_finish(app_t* app, app_import_f95zone_t* import) {
    if(f95zone_thread_match_array_empty_p(import->threads)) {
        app_msgbox_push(
            app,
            msgbox_init(
                MSGBOX_LEVEL_WARN,
                "No threads",
                import->bookmarks ?
                    "Your F95zone bookmark list contains no valid threads to import!" :
                    "Your F95zone watched list contains no valid threads to import!"));
        app_import_f95zone_end(app, import, NULL);
        return;
    }
    PLAT_LOG_D(
        PFX,
        "Found %zu threads in F95zone %s",
        f95zone_thread_match_array_size(import->threads),
        import->bookmarks ? "bookmarks" : "watched");
    app_import_t* queued = app_import_list_push_back_new(app->imports);
    f95zone_thread_match_array_swap((*queued)->threads, import->threads);
    (*queued)->force_summary = true;
    app_import_f95zone_end(app, import, NULL);
}

static void app_import_f95zone_next(app_t* app, app_import_f95zone_t* import);

static void app_import_f95zone_done(app_t* app, void* ctx, net_response_t* response) {
    app_import_f95zone_t* import = ctx;
    if(response->error == NET_ERROR_CANCELLED) {
        app->refresh.failed = true;
        app_import_f95zone_end(app, import, NULL);
        return;
    }
    if(response->error != NET_ERROR_NONE) {
        app_import_f95zone_end(app, import, net_response_msgbox(response));
        return;
    }
    const f95zone_result_t result = f95zone_classify(response->body);
    if(result != F95ZONE_RESULT_OK) {
        msgbox_t* msgbox = f95zone_result_msgbox(result, response->body);
        app->refresh.failed = true;
        app_import_f95zone_end(app, import, msgbox);
        return;
    }
    size_t count;
    const app_import_f95zone_list_t* lists = app_import_f95zone_lists(import, &count);
    const size_t size = m_bstring_size(response->body);
    const bool more = f95zone_list_threads(
        m_bstring_view(response->body, 0, size),
        size,
        lists[import->list].type,
        import->threads);
    app->refresh.progress++;
    if(more && import->page < APP_IMPORT_F95ZONE_MAX_PAGES) {
        import->page++;
    } else {
        import->list++;
        import->page = 1;
    }
    if(import->list == count) {
        app_import_f95zone_finish(app, import);
    } else {
        app_import_f95zone_next(app, import);
    }
}

static void app_import_f95zone_next(app_t* app, app_import_f95zone_t* import) {
    size_t count;
    const app_import_f95zone_list_t* lists = app_import_f95zone_lists(import, &count);
    m_string_t url;
    m_string_init_set_cstr(url, app_f95zone_host(app));
    m_string_cat_printf(url, lists[import->list].path, import->page);
    app->refresh.total++;
    app_f95zone_request(
        app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .refresh = true,
            .done = app_import_f95zone_done,
            .ctx = import,
        });
    m_string_clear(url);
}

static void app_import_f95zone_logged_in(app_t* app, void* ctx, app_f95zone_login_t result) {
    app_import_f95zone_t* import = ctx;
    if(app->refresh.failed || result != APP_F95ZONE_LOGIN_OK) {
        // Errors were already shown, Python stops quietly when not logged in
        if(result != APP_F95ZONE_LOGIN_FAILED) app->refresh.failed = true;
        app_import_f95zone_end(app, import, NULL);
        return;
    }
    app->refresh.progress = 1;
    app_import_f95zone_next(app, import);
}

bool app_import_f95zone(app_t* app, bool bookmarks) {
    app_refresh_t* refresh = &app->refresh;
    if(refresh->active) return false;
    refresh->active = true;
    refresh->library = false;
    refresh->full = false;
    refresh->failed = false;
    refresh->notifs = false;
    refresh->progress = 0;
    refresh->total = 1;
    app_import_f95zone_t* import = malloc(sizeof(app_import_f95zone_t));
    *import = (app_import_f95zone_t){.bookmarks = bookmarks, .list = 0, .page = 1};
    f95zone_thread_match_array_init(import->threads);
    PLAT_LOG_D(PFX, "Importing F95zone %s", bookmarks ? "bookmarks" : "watched");
    app_f95zone_assert_login(app, true, app_import_f95zone_logged_in, import);
    return true;
}
