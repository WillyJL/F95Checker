#include "_app.h"

#include <stdatomic.h>
#include <unistd.h>

#include "downloads/downloads.h"

#define PFX "Downloads"

// Like Python, a day
#define APP_DOWNLOAD_TIMEOUT (3600 * 24)

// One request of a download, only the data function touches it until done
struct app_download_transfer_t {
    app_t* app;
    app_download_t* download;
    FILE* file;
    // Where this request writes from, 0 when the server ignores the range and sends everything
    int64_t offset;
    // Written so far, for progress on the main thread
    _Atomic int64_t position;
    int32_t status;
    bool started;
    bool write_failed;
    int write_errno;
    // The first request of the download, which tells the size and whether ranges work
    bool first;
};

static float64_t app_downloads_now() {
    return (float64_t)plat_time_get_mono_ms() / 1000.0;
}

void app_downloads_init(app_t* app) {
    app_download_ptr_array_init(app->downloads);
}

static void app_download_free(app_download_t* download) {
    plat_assert(download->request == NULL && download->job == NULL);
    m_string_clear(download->id);
    m_string_clear(download->name);
    plat_path_free(download->path);
    m_string_clear(download->sha1);
    m_string_clear(download->extracted);
    m_string_clear(download->error);
    m_string_clear(download->url);
    cookie_dict_clear(download->cookies);
    free(download);
}

void app_downloads_free(app_t* app) {
    for each(app_download_t**, download, app_download_ptr_array_t, app->downloads) {
        app_download_free(*download);
    }
    app_download_ptr_array_clear(app->downloads);
}

plat_path_t* app_downloads_dir(app_t* app) {
    plat_path_t* dir = app->settings->downloads_dir[PLAT_OS];
    if(dir != NULL && plat_path_cstr(dir)[0] != '\0') {
        return plat_path_dup(dir);
    }
    return app_default_downloads_dir();
}

app_download_t* app_download_find(app_t* app, const char* id) {
    for each(app_download_t**, download, app_download_ptr_array_t, app->downloads) {
        if(m_string_equal_cstr_p((*download)->id, id)) return *download;
    }
    return NULL;
}

app_download_t* app_download_add(
    app_t* app,
    const char* id,
    const char* name,
    plat_path_t* path,
    int32_t path_nest_level,
    const char* sha1) {
    if(app_download_find(app, id) != NULL) return NULL;
    app_download_t* download = malloc(sizeof(app_download_t));
    *download = (app_download_t){
        .path = plat_path_dup(path),
        .path_nest_level = path_nest_level,
        .state = APP_DOWNLOAD_PREPARING,
        .total = -1,
        .can_resume = -1,
    };
    m_string_init_set_cstr(download->id, id);
    m_string_init_set_cstr(download->name, name);
    m_string_init_set_cstr(download->sha1, sha1 != NULL ? sha1 : "");
    m_string_init(download->extracted);
    m_string_init(download->error);
    m_string_init(download->url);
    cookie_dict_init(download->cookies);
    app_download_ptr_array_push_back(app->downloads, download);
    return download;
}

void app_download_remove(app_t* app, app_download_t* download) {
    plat_assert(
        download->state == APP_DOWNLOAD_PREPARING || download->state == APP_DOWNLOAD_STOPPED);
    for each(app_download_t**, item, app_download_ptr_array_t, app->downloads) {
        if(*item != download) continue;
        app_download_ptr_array_remove(app->downloads, item_it);
        break;
    }
    app_download_free(download);
}

bool app_download_failed(const app_download_t* download) {
    return !m_string_empty_p(download->error) || download->progress != download->total;
}

float64_t app_download_speed(const app_download_t* download) {
    return downloads_speed_get(&download->speed, app_downloads_now());
}

static void app_download_stopped(app_download_t* download) {
    download->state = APP_DOWNLOAD_STOPPED;
    if(!m_string_empty_p(download->error)) {
        PLAT_LOG_W(
            PFX,
            "'%s' stopped: %s",
            m_string_get_cstr(download->id),
            m_string_get_cstr(download->error));
    } else {
        PLAT_LOG_I(PFX, "'%s' done", m_string_get_cstr(download->id));
    }
}

// What a job needs, copied so the worker doesn't touch the download
typedef struct {
    app_t* app;
    app_download_t* download;
    job_t* job;
    plat_path_t* path;
    m_string_t extracted;
    const char* extension;
    int32_t path_nest_level;
    m_string_t sha1;
    bool ok;
    m_string_t error;
    // Set by the worker, applied on the main thread at most once per tick
    atomic_uint_fast64_t progress;
    atomic_uint_fast64_t total;
    atomic_bool progress_queued;
} app_download_job_t;

// Posted by the worker before the job is done, so the job is still there
static void app_download_job_apply_progress(void* ctx) {
    app_download_job_t* job = ctx;
    atomic_store(&job->progress_queued, false);
    job->download->step_progress = atomic_load(&job->progress);
    job->download->step_total = atomic_load(&job->total);
}

static bool app_download_job_progress(void* ctx, uint64_t progress, uint64_t total) {
    app_download_job_t* job = ctx;
    atomic_store(&job->progress, progress);
    atomic_store(&job->total, total);
    if(!atomic_exchange(&job->progress_queued, true)) {
        plat_run_soon(app_download_job_apply_progress, job);
    }
    return job_is_cancelled(job->job);
}

static app_download_job_t* app_download_job_init(app_t* app, app_download_t* download) {
    app_download_job_t* job = malloc(sizeof(app_download_job_t));
    *job = (app_download_job_t){
        .app = app,
        .download = download,
        .path = plat_path_dup(download->path),
        .path_nest_level = download->path_nest_level,
    };
    m_string_init_set(job->extracted, download->extracted);
    m_string_init(job->sha1);
    m_string_init(job->error);
    atomic_init(&job->progress, 0);
    atomic_init(&job->total, 0);
    atomic_init(&job->progress_queued, false);
    download->step_progress = 0;
    download->step_total = 0;
    return job;
}

static void app_download_job_free(app_download_job_t* job) {
    plat_path_free(job->path);
    m_string_clear(job->extracted);
    m_string_clear(job->sha1);
    m_string_clear(job->error);
    free(job);
}

static void app_download_submit_job(app_download_job_t* job, job_work_t work, job_done_t done) {
    job->download->job = jobs_submit(job->app->jobs, work, done, job);
}

static void app_download_extract_work(job_t* job, void* ctx) {
    app_download_job_t* extract = ctx;
    extract->job = job;
    extract->ok = downloads_extract(
        plat_path_cstr(extract->path),
        extract->extension,
        m_string_get_cstr(extract->extracted),
        app_download_job_progress,
        extract,
        extract->error);
}

static void app_download_extract_done(void* ctx, bool cancelled) {
    app_download_job_t* extract = ctx;
    app_download_t* download = extract->download;
    download->job = NULL;
    if(cancelled) {
        m_string_set_cstr(download->error, "Interrupted by user");
    } else if(!extract->ok) {
        m_string_set(download->error, extract->error);
    }
    app_download_stopped(download);
    app_download_job_free(extract);
}

static void app_download_extract(app_t* app, app_download_t* download) {
    const char* extension = downloads_archive_extension(plat_path_cstr(download->path));
    if(!app->settings->downloads_extract || extension == NULL) {
        app_download_stopped(download);
        return;
    }
    download->state = APP_DOWNLOAD_EXTRACTING;
    // Without the whole extension unlike Python's with_suffix(""), so "game.tar.gz" doesn't
    // become "game.tar"
    const char* path = plat_path_cstr(download->path);
    m_string_set_cstrn(download->extracted, path, strlen(path) - strlen(extension));
    app_download_job_t* extract = app_download_job_init(app, download);
    extract->extension = extension;
    app_download_submit_job(extract, app_download_extract_work, app_download_extract_done);
}

static void app_download_verify_work(job_t* job, void* ctx) {
    app_download_job_t* verify = ctx;
    verify->job = job;
    verify->ok = downloads_sha1(
        verify->path,
        app_download_job_progress,
        verify,
        verify->sha1,
        verify->error);
}

static void app_download_verify_done(void* ctx, bool cancelled) {
    app_download_job_t* verify = ctx;
    app_download_t* download = verify->download;
    app_t* app = verify->app;
    download->job = NULL;
    if(cancelled) {
        m_string_set_cstr(download->error, "Interrupted by user");
        app_download_stopped(download);
    } else if(!verify->ok) {
        m_string_set(download->error, verify->error);
        app_download_stopped(download);
    } else if(strcasecmp(m_string_get_cstr(verify->sha1), m_string_get_cstr(download->sha1)) != 0) {
        m_string_set_cstr(download->error, "SHA1 checksum mismatch");
        app_download_stopped(download);
    } else {
        app_download_extract(app, download);
    }
    app_download_job_free(verify);
}

static void app_download_verify(app_t* app, app_download_t* download) {
    if(m_string_empty_p(download->sha1)) {
        app_download_extract(app, download);
        return;
    }
    download->state = APP_DOWNLOAD_VERIFYING;
    app_download_submit_job(
        app_download_job_init(app, download),
        app_download_verify_work,
        app_download_verify_done);
}

static void app_download_data(net_request_t* request, void* ctx, const void* data, size_t size) {
    app_download_transfer_t* transfer = ctx;
    if(!transfer->started) {
        transfer->started = true;
        transfer->status = net_request_status(request);
        if(transfer->status == 200 && transfer->offset > 0) {
            // The range was ignored, it all comes again
            transfer->offset = 0;
            atomic_store(&transfer->position, 0);
            if(fseeko(transfer->file, 0, SEEK_SET) != 0) {
                transfer->write_failed = true;
                transfer->write_errno = errno;
            }
        }
    }
    // Error pages aren't the file
    if(transfer->status != 200 && transfer->status != 206) return;
    if(transfer->write_failed) return;
    if(fwrite(data, 1, size, transfer->file) != size) {
        transfer->write_failed = true;
        transfer->write_errno = errno;
        net_cancel(request);
        return;
    }
    atomic_fetch_add(&transfer->position, (int64_t)size);
}

static void app_download_progress(void* ctx, int64_t received, int64_t total) {
    UNUSED(received);
    app_download_transfer_t* transfer = ctx;
    app_download_t* download = transfer->download;
    download->progress = atomic_load(&transfer->position);
    downloads_speed_add(&download->speed, app_downloads_now(), download->progress);
    // Of the whole file only when it's all sent
    if(download->total < 0 && transfer->first && total > 0) {
        download->total = total;
    }
}

static void app_download_submit(app_t* app, app_download_t* download, bool first);

static void app_download_done(void* ctx, net_response_t* response) {
    app_download_transfer_t* transfer = ctx;
    app_t* app = transfer->app;
    app_download_t* download = transfer->download;
    download->request = NULL;
    download->transfer = NULL;

    const int64_t position = atomic_load(&transfer->position);
    if(fflush(transfer->file) != 0 && !transfer->write_failed) {
        transfer->write_failed = true;
        transfer->write_errno = errno;
    }
    // Leftovers past what this request wrote, when it started over
    if(ftruncate(fileno(transfer->file), (off_t)position) != 0 && !transfer->write_failed) {
        transfer->write_failed = true;
        transfer->write_errno = errno;
    }
    fclose(transfer->file);
    download->progress = position;
    downloads_speed_add(&download->speed, app_downloads_now(), download->progress);

    const bool status_ok = response->status == 200 || response->status == 206;
    if(transfer->first && status_ok) {
        const char* ranges = net_response_header(response, "Accept-Ranges");
        download->can_resume = ranges != NULL && strcmp(ranges, "bytes") == 0;
        const char* length = net_response_header(response, "Content-Length");
        if(download->total < 0 && length != NULL && response->status == 200) {
            download->total = strtoll(length, NULL, 10);
        }
    }

    if(transfer->write_failed) {
        m_string_printf(
            download->error,
            "Could not write to %s: %s",
            plat_path_cstr(download->path),
            strerror(transfer->write_errno));
    } else if(response->error == NET_ERROR_CANCELLED) {
        m_string_set_cstr(download->error, "Interrupted by user");
    } else if(response->status != 0 && !status_ok) {
        // Python would have saved the error page as the file
        m_string_printf(download->error, "The server responded with status %d", response->status);
    } else if(response->error != NET_ERROR_NONE) {
        // Python only resumes cut short transfers, starting over without ranges would keep adding
        // to the file. Here it stops if no data came, which Python would retry forever.
        if(download->can_resume == 1 && download->total > 0 && position < download->total &&
           position > transfer->offset) {
            PLAT_LOG_D(
                PFX,
                "Resuming '%s' at %lld: %s",
                m_string_get_cstr(download->id),
                (long long)position,
                m_string_get_cstr(response->error_message));
            free(transfer);
            app_download_submit(app, download, false);
            return;
        }
        m_string_set(download->error, response->error_message);
    } else {
        // Python leaves the size unknown and fails then
        if(download->total < 0) download->total = position;
        free(transfer);
        app_download_verify(app, download);
        return;
    }
    free(transfer);
    app_download_stopped(download);
}

static void app_download_submit(app_t* app, app_download_t* download, bool first) {
    app_download_transfer_t* transfer = malloc(sizeof(app_download_transfer_t));
    *transfer = (app_download_transfer_t){
        .app = app,
        .download = download,
        .offset = first ? 0 : download->progress,
        .first = first,
    };
    atomic_init(&transfer->position, transfer->offset);

    if(first) {
        plat_path_t* parent = plat_path_dup(download->path);
        plat_path_parent(parent);
        plat_path_mkdir(parent, true);
        plat_path_free(parent);
    }
    transfer->file = plat_path_open(download->path, first ? "wb" : "r+b");
    if(transfer->file != NULL && fseeko(transfer->file, (off_t)transfer->offset, SEEK_SET) != 0) {
        fclose(transfer->file);
        transfer->file = NULL;
    }
    if(transfer->file == NULL) {
        m_string_printf(
            download->error,
            "Could not write to %s: %s",
            plat_path_cstr(download->path),
            strerror(errno));
        free(transfer);
        app_download_stopped(download);
        return;
    }

    // Python asks up to the total, which is one byte past the end
    char range[64];
    snprintf(range, sizeof(range), "bytes=%lld-", (long long)transfer->offset);
    const net_header_t headers[] = {{"Range", range}};
    download->transfer = transfer;
    download->request = net_submit(
        app->net,
        &(net_request_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(download->url),
            .headers = headers,
            .headers_count = first ? 0 : ARRAY_LEN(headers),
            .cookies = &download->cookies,
            .timeout = APP_DOWNLOAD_TIMEOUT,
            .data = app_download_data,
            .progress = app_download_progress,
            .done = app_download_done,
            .ctx = transfer,
        });
}

static void app_download_begin(app_t* app, app_download_t* download) {
    download->progress = 0;
    download->total = -1;
    download->cancel = false;
    download->can_resume = -1;
    m_string_reset(download->error);
    m_string_reset(download->extracted);
    download->state = APP_DOWNLOAD_DOWNLOADING;
    downloads_speed_reset(&download->speed, app_downloads_now(), 0);
    PLAT_LOG_I(PFX, "Downloading '%s'", m_string_get_cstr(download->id));
    app_download_submit(app, download, true);
}

void app_download_start(
    app_t* app,
    app_download_t* download,
    const char* url,
    const cookie_dict_t cookies) {
    plat_assert(download->state == APP_DOWNLOAD_PREPARING);
    m_string_set_cstr(download->url, url);
    cookie_dict_set(download->cookies, cookies);
    app_download_begin(app, download);
}

void app_download_stop(app_t* app, app_download_t* download) {
    UNUSED(app);
    if(download->request == NULL) return;
    download->cancel = true;
    net_cancel(download->request);
}

static void app_download_delete_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_download_job_t* del = ctx;
    downloads_delete(
        plat_path_cstr(del->path),
        m_string_get_cstr(del->extracted),
        del->path_nest_level);
}

static void app_download_delete_done(void* ctx, bool cancelled) {
    app_download_job_t* del = ctx;
    app_t* app = del->app;
    app_download_t* download = del->download;
    download->job = NULL;
    app_download_job_free(del);
    download->state = APP_DOWNLOAD_STOPPED;
    if(download->retry && !cancelled) {
        download->retry = false;
        app_download_begin(app, download);
    } else {
        app_download_remove(app, download);
    }
}

static void app_download_delete_files(app_t* app, app_download_t* download, bool retry) {
    plat_assert(download->state == APP_DOWNLOAD_STOPPED);
    download->state = APP_DOWNLOAD_DELETING;
    download->retry = retry;
    app_download_submit_job(
        app_download_job_init(app, download),
        app_download_delete_work,
        app_download_delete_done);
}

void app_download_retry(app_t* app, app_download_t* download) {
    app_download_delete_files(app, download, true);
}

void app_download_delete(app_t* app, app_download_t* download) {
    app_download_delete_files(app, download, false);
}

void app_download_open(app_t* app, app_download_t* download, bool folder) {
    m_string_t what;
    if(folder && !app_download_failed(download) && !m_string_empty_p(download->extracted)) {
        m_string_init_set(what, download->extracted);
    } else {
        m_string_init_set_cstr(what, plat_path_cstr(download->path));
        if(folder) {
            plat_path_t* parent = plat_path_dup(download->path);
            plat_path_parent(parent);
            m_string_set_cstr(what, plat_path_cstr(parent));
            plat_path_free(parent);
        }
    }
    m_string_t error;
    m_string_init(error);
    if(!app_open_default(app, m_string_get_cstr(what), NULL, error)) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Open error",
            "Couldn't open the downloaded file or folder.");
        m_string_set(msgbox->more, error);
        app_msgbox_push(app, msgbox);
    }
    m_string_clear(error);
    m_string_clear(what);
}
