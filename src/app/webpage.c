#include "_app.h"

#include <dirent.h>
#include <unistd.h>

#include "html/html.h"

#define PFX "App"

// Python's temp_prefix, cleaned up at exit
#define APP_TEMP_PREFIX "F95Checker-Temp-"

// Next to the app, where the build and the package put chrome.zip and firefox.zip
#define APP_BROWSER_EXTENSIONS_DIR_NAME "browser"

// Like Python's tempfile.gettempdir()
static const char* app_temp_dir() {
    const char* tmp = getenv("TMPDIR");
    return tmp != NULL && tmp[0] != '\0' ? tmp : "/tmp";
}

void app_temp_files_cleanup(app_t* app) {
    if(!app->temp_files) return;
    const char* dir_path = app_temp_dir();
    DIR* dir = opendir(dir_path);
    if(dir == NULL) return;
    m_string_t path;
    m_string_init(path);
    struct dirent* entry;
    while((entry = readdir(dir)) != NULL) {
        if(strncmp(entry->d_name, APP_TEMP_PREFIX, strlen(APP_TEMP_PREFIX)) != 0) continue;
        m_string_printf(path, "%s/%s", dir_path, entry->d_name);
        unlink(m_string_get_cstr(path));
    }
    closedir(dir);
    m_string_clear(path);
}

bool app_temp_file_write(
    app_t* app,
    const char* suffix,
    const void* data,
    size_t size,
    m_string_ptr out,
    m_string_ptr error) {
    m_string_printf(out, "%s/" APP_TEMP_PREFIX "XXXXXX%s", app_temp_dir(), suffix);
    char* path = strdup(m_string_get_cstr(out));
    const int fd = mkstemps(path, (int)strlen(suffix));
    if(fd >= 0) app->temp_files = true;
    bool written = fd >= 0;
    if(written) {
        const char* bytes = data;
        size_t left = size;
        while(written && left > 0) {
            const ssize_t count = write(fd, bytes, left);
            written = count > 0;
            if(written) {
                bytes += count;
                left -= (size_t)count;
            }
        }
        close(fd);
    }
    if(written) {
        m_string_set_cstr(out, path);
    } else {
        m_string_printf(error, "%s: %s", path, strerror(errno));
        if(fd >= 0) unlink(path);
    }
    free(path);
    return written;
}

static void app_webpage_downloaded(app_t* app, void* ctx, net_response_t* response) {
    m_string_ptr url = ctx;
    if(response->error != NET_ERROR_NONE) {
        if(response->error != NET_ERROR_CANCELLED) {
            app_msgbox_push(app, net_response_msgbox(response));
        }
        m_string_clear(url);
        free(url);
        return;
    }
    // Saved whatever it is like Python, error pages included
    html_t* html = html_init(
        m_bstring_view(response->body, 0, m_bstring_size(response->body)),
        m_bstring_size(response->body));
    m_string_t page;
    m_string_t file;
    m_string_t error;
    m_string_init(page);
    m_string_init(file);
    m_string_init(error);
    if(html != NULL) {
        html_absolute_urls(html, app_f95zone_host(app));
        html_serialize(html, page);
        html_free(html);
    }
    if(html == NULL) {
        m_string_set_cstr(error, "Couldn't parse the page");
    } else if(
        app_temp_file_write(
            app,
            ".html",
            m_string_get_cstr(page),
            m_string_size(page),
            file,
            error)) {
        PLAT_LOG_D(PFX, "Saved %s as %s", m_string_get_cstr(url), m_string_get_cstr(file));
        m_string_t uri;
        m_string_init_printf(uri, "file://%s", m_string_get_cstr(file));
        app_open_webpage_url(app, m_string_get_cstr(uri));
        m_string_clear(uri);
    }
    if(!m_string_empty_p(error)) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Open webpage error",
            "Something went wrong saving the webpage:\n");
        m_string_cat(msgbox->message, error);
        app_msgbox_push(app, msgbox);
    }
    m_string_clear(page);
    m_string_clear(file);
    m_string_clear(error);
    m_string_clear(url);
    free(url);
}

static void app_webpage_logged_in(app_t* app, void* ctx, app_f95zone_login_t result) {
    m_string_ptr url = ctx;
    if(result != APP_F95ZONE_LOGIN_OK) {
        m_string_clear(url);
        free(url);
        return;
    }
    app_f95zone_request(
        app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .done = app_webpage_downloaded,
            .ctx = url,
        });
}

static bool app_webpage_is_f95zone(app_t* app, const char* url) {
    const char* host = app_f95zone_host(app);
    const size_t host_len = strlen(host);
    return f95zone_is_url(url) || (strncmp(url, host, host_len) == 0 && url[host_len] == '/');
}

void app_open_webpage(app_t* app, const char* url) {
    if(!app->settings->browser_html || !app_webpage_is_f95zone(app, url)) {
        app_open_webpage_url(app, url);
        return;
    }
    // Python's download_webpage(), so the browser doesn't need to be logged in
    m_string_ptr copy = malloc(sizeof(m_string_t));
    m_string_init_set_cstr(copy, url);
    app_f95zone_assert_login(app, false, app_webpage_logged_in, copy);
}

plat_path_t* app_browser_extensions_dir() {
    plat_path_t* dir = plat_path_init_self();
    if(dir != NULL) {
        plat_path_parent(dir);
        plat_path_join(dir, APP_BROWSER_EXTENSIONS_DIR_NAME);
    }
    return dir;
}

void app_browser_extensions_open(app_t* app) {
    plat_path_t* dir = app_browser_extensions_dir();
    m_string_t error;
    m_string_init(error);
    if(dir == NULL) {
        m_string_set_cstr(error, "The app's own path is unknown");
    }
    if(dir == NULL || !app_open_default(app, plat_path_cstr(dir), NULL, error)) {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Open error",
            "Couldn't open the browser extensions folder.");
        m_string_set(msgbox->more, error);
        app_msgbox_push(app, msgbox);
    }
    m_string_clear(error);
    plat_path_free(dir);
}
