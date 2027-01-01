#pragma once

#include "app.h"

// Appends text escaped for a query parameter or form value, unlike net's escaping of whole urls
void app_query_escape(const char* text, m_string_ptr out);
// Applies connection settings to new requests
void app_net_configure(app_t* app);
net_proxy_t app_net_proxy(proxy_type_t proxy_type);

void app_refresh_init(app_t* app);
// After the last part of a refresh, including the notifications check
void app_refresh_end(app_t* app);
// Checks the notifications as part of the running refresh, which it ends
void app_notifs_run(app_t* app);
// After the requests are done
void app_refresh_free(app_t* app);

void app_images_init(app_t* app);
// After the jobs are done
void app_images_free(app_t* app);
// Renames are quick, so it's done right away to keep the files in step with the game
void app_images_game_move(app_t* app, game_id_t old_id, game_id_t new_id);
// With its previews, on a worker
void app_images_game_delete(app_t* app, game_id_t id);
// Its cover is known now even if the scan saw it differently, and gets reloaded
void app_images_touch(app_t* app, game_id_t id);
// Starts compressing the next queued cover unless one is being compressed
void app_images_compress_next(app_t* app);

void app_previews_init(app_t* app);
// After the requests and jobs are done
void app_previews_free(app_t* app);
// Saved as a preview of the game instead, named after the url like Python
app_image_download_t* app_image_download_preview(
    app_t* app,
    game_id_t id,
    const char* url,
    app_image_download_done_t done,
    void* ctx);
// Of the file it was saved to, empty if none
const char* app_image_download_file(app_image_download_t* download);
// "dead" or "blocked" when it's gone
const char* app_image_download_url(app_image_download_t* download);

// Python's size for browsing in the integrated browser
#define APP_WEBVIEW_BROWSER_WIDTH  1269
#define APP_WEBVIEW_BROWSER_HEIGHT 969

void app_f95zone_init(app_t* app);
// Before the requests are done, gives back the ones waiting for something else
void app_f95zone_stop(app_t* app);
// After the requests are done
void app_f95zone_free(app_t* app);
// Like Python's f95_host, the start of all F95zone urls
const char* app_f95zone_host(app_t* app);
// Cancels the requests of refresh tasks
void app_f95zone_cancel_refresh(app_t* app);
// For tests, instead of Python's 5 seconds more for each ratelimit retry, 2 minutes for captchas
// and a second between forum requests
void app_f95zone_set_waits(
    app_t* app,
    int32_t ratelimit_step_ms,
    int32_t captcha_timeout_ms,
    int32_t forum_interval_ms);

// Opens it as is, without browser_html
void app_open_webpage_url(app_t* app, const char* url);
// Like Python at exit, removes the temp files of all instances, but only once this one made some
void app_temp_files_cleanup(app_t* app);
// Writes data to a new temp file that's cleaned up at exit, its path in out. False with an error
// otherwise.
bool app_temp_file_write(
    app_t* app,
    const char* suffix,
    const void* data,
    size_t size,
    m_string_ptr out,
    m_string_ptr error);

void app_ddl_init(app_t* app);
// After the requests are done
void app_ddl_free(app_t* app);

void app_rpdl_init(app_t* app);
// After the requests are done
void app_rpdl_free(app_t* app);

void app_search_init(app_t* app);
// After the requests are done
void app_search_free(app_t* app);

void app_downloads_init(app_t* app);
// After the requests and jobs are done
void app_downloads_free(app_t* app);

void app_webviews_init(app_t* app);
// Closes the ones not detached
void app_webviews_free(app_t* app);
// app->webview_exe, otherwise the one shipped with the app, NULL if the app's own path is unknown
plat_path_t* app_webview_exe(app_t* app);
// The browser/ dir next to the app with the extension packages, NULL if the app's path is unknown
plat_path_t* app_browser_extensions_dir();

void app_launches_init(app_t* app);
// After the jobs are done and before the games are freed, saves the playtime of running games
void app_launches_free(app_t* app);
void app_launches_game_move(app_t* app, game_id_t old_id, game_id_t new_id);
// Opens with the default app like Python's default_open(), safe from any thread. Error is set when
// it fails.
bool app_open_default(app_t* app, const char* what, const char* cwd, m_string_ptr error);

// Like Python's Path.home(), empty if there is none
plat_path_t* app_home_dir();
// NULL with why in error if home is empty, as the data dir would be relative to wherever it started
plat_path_t* app_data_dir_in(plat_path_t* home, m_string_ptr error);

// Discovery of Wine runners with what it needs copied from the main thread
typedef struct app_wine_scan_t app_wine_scan_t;
app_wine_scan_t* app_wine_scan_init(app_t* app);
// Blocking, on any thread
void app_wine_scan_run(app_wine_scan_t* scan);
// Main thread, replaces the found runners
void app_wine_scan_apply(app_wine_scan_t* scan);
// Name of the runner the wrapper uses after running, NULL if none
const char* app_wine_scan_match(app_wine_scan_t* scan, const char* wrapper);
void app_wine_scan_free(app_wine_scan_t* scan);

void app_autostart_init(app_t* app);
void app_autostart_free(app_t* app);
