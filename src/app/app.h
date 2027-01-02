#pragma once

#include "browser/browser.h"
#include "db/db.h"
#include "downloads/speed.h"
#include "f95zone/f95zone.h"
#include "game/game.h"
#include "images/layout.h"
#include "jobs/jobs.h"
#include "net/net.h"
#include "refresh.h"
#include "rpc/rpc.h"
#include "rpdl/rpdl.h"
#include "settings/settings.h"
#include "types/cookie.h"
#include "types/label.h"
#include "types/msgbox.h"
#include "types/tab.h"
#include "webview/webview.h"
#include "wine/wine.h"

#define APP_IMAGES_DIR_NAME "temp.images" // TODO: change when its ready, together with the db
#define APP_LOCK_NAME       "instance.lock"
// Python's lock, one per machine. Also taken so neither version runs while the other uses the db.
#if PLAT_OS == PLAT_OS_WINDOWS
#define APP_LOCK_PYTHON NULL // TODO: Python's named mutex "F95Checker"
#else
#define APP_LOCK_PYTHON "/tmp/Singleton-F95Checker.lock"
#endif
// Of the data in the db, older ones are upgraded by the steps in app_db_upgrade(). 1 is the first
// one of the C version, Python ones are all 0.
#define APP_DB_VERSION 1

// Bumped when a game's cover changes, for reloading it
M_DICT_DEF2(app_image_versions, game_id_t, M_OPL_game_id_t(), uint32_t, M_BASIC_OPLIST)
#define M_OPL_app_image_versions_t() \
    M_DICT_OPLIST(app_image_versions, M_OPL_game_id_t(), M_BASIC_OPLIST)

// Why a cover couldn't be compressed
M_DICT_DEF2(app_image_errors, game_id_t, M_OPL_game_id_t(), m_string_t, M_STRING_OPLIST)
#define M_OPL_app_image_errors_t() \
    M_DICT_OPLIST(app_image_errors, M_OPL_game_id_t(), M_STRING_OPLIST)

typedef struct app_compress_t app_compress_t;
typedef struct app_compress_scan_t app_compress_scan_t;

typedef struct app_previews_t app_previews_t;
M_DICT_DEF2(app_previews_dict, game_id_t, M_OPL_game_id_t(), app_previews_t*, M_PTR_OPLIST)
#define M_OPL_app_previews_dict_t() \
    M_DICT_OPLIST(app_previews_dict, M_OPL_game_id_t(), M_PTR_OPLIST)

typedef struct app_launches_t app_launches_t;

typedef struct app_f95zone_t app_f95zone_t;
typedef struct app_search_t app_search_t;
typedef struct app_ddl_t app_ddl_t;
typedef struct app_rpdl_t app_rpdl_t;
typedef struct app_f95zone_request_t app_f95zone_request_t;

typedef enum : uint8_t {
    APP_DOWNLOAD_PREPARING,
    APP_DOWNLOAD_DOWNLOADING,
    APP_DOWNLOAD_VERIFYING,
    APP_DOWNLOAD_EXTRACTING,
    APP_DOWNLOAD_STOPPED,
    APP_DOWNLOAD_DELETING,
} app_download_state_t;

typedef struct app_download_transfer_t app_download_transfer_t;

// Python's FileDownload, only changed by the app
typedef struct {
    // Python's "{game id}/{file name}"
    m_string_t id;
    m_string_t name;
    plat_path_t* path;
    // Parent dirs made for it, removed with it when left empty
    int32_t path_nest_level;
    // Lowercase hex, empty to skip verifying
    m_string_t sha1;
    app_download_state_t state;
    int64_t progress;
    // -1 while unknown
    int64_t total;
    downloads_speed_t speed;
    // Of verifying or extracting, 0 total while unknown
    uint64_t step_progress;
    uint64_t step_total;
    bool cancel;
    // Where it was extracted, empty if it wasn't
    m_string_t extracted;
    // Why it stopped early, empty if it didn't
    m_string_t error;
    m_string_t url;
    cookie_dict_t cookies;
    // Whether the server takes ranges to resume, -1 until known
    int8_t can_resume;
    // Starts again once deleted
    bool retry;
    net_request_t* request;
    app_download_transfer_t* transfer;
    job_t* job;
} app_download_t;
M_ARRAY_DEF(app_download_ptr_array, app_download_t*, M_PTR_OPLIST)
#define M_OPL_app_download_ptr_array_t() M_ARRAY_OPLIST(app_download_ptr_array, M_PTR_OPLIST)

typedef struct app_webview_t app_webview_t;
M_ARRAY_DEF(app_webview_array, app_webview_t*, M_PTR_OPLIST)
#define M_OPL_app_webview_array_t() M_ARRAY_OPLIST(app_webview_array, M_PTR_OPLIST)

typedef enum : uint8_t {
    APP_LAUNCH_IDLE,
    APP_LAUNCH_STARTING,
    APP_LAUNCH_PLAYING,
} app_launch_state_t;

// An executable that wasn't found when launching or opening its folder, for the gui to ask for
// another one like Python
M_TUPLE_DEF2(app_exe_missing, (id, game_id_t), (executable, m_string_t), (folder, bool))
#define M_OPL_app_exe_missing_t() \
    M_TUPLE_OPLIST(app_exe_missing, M_OPL_game_id_t(), M_OPL_m_string_t(), M_BOOL_OPLIST)
M_LIST_DUALF_DEF(app_exe_missing_list, app_exe_missing_t)
#define M_OPL_app_exe_missing_list_t() \
    M_LIST_DUALF_OPLIST(app_exe_missing_list, M_OPL_app_exe_missing_t())

// Threads read from a file, for the gui to add like Python
M_TUPLE_DEF2(app_import, (threads, f95zone_thread_match_array_t), (force_summary, bool))
#define M_OPL_app_import_t() \
    M_TUPLE_OPLIST(app_import, M_OPL_f95zone_thread_match_array_t(), M_BOOL_OPLIST)
M_LIST_DUALF_DEF(app_import_list, app_import_t)
#define M_OPL_app_import_list_t() M_LIST_DUALF_OPLIST(app_import_list, M_OPL_app_import_t())

// Same port as Python, so the browser extensions find either version
#define APP_RPC_PORT (57095)

// Asked through RPC, for the gui to do
typedef enum : uint8_t {
    APP_WINDOW_SHOW,
    APP_WINDOW_HIDE,
    APP_WINDOW_REFRESH_STYLES,
} app_window_request_t;
M_LIST_DUALF_DEF(app_window_request_list, app_window_request_t, M_POD_OPLIST)
#define M_OPL_app_window_request_list_t() \
    M_LIST_DUALF_OPLIST(app_window_request_list, M_POD_OPLIST)

typedef struct app_t {
    plat_path_t* data_dir;
    plat_path_t* images_dir;
    // Covers moved from Python's layout and found
    bool images_loaded;
    images_covers_t images_covers;
    // Changed while loading
    game_id_set_t images_touched;
    net_limit_t* images_attachments_limit;
    app_image_versions_t images_versions;
    uint32_t images_next_version;
    // Compression of covers then previews, one at a time in the background like Python
    app_compress_t* images_compress;
    app_compress_scan_t* images_compress_scan;
    game_id_array_t images_compress_queue;
    images_preview_files_t images_compress_previews;
    app_image_errors_t images_compress_errors;
    // Of the games whose previews are shown
    app_previews_dict_t images_previews;
    size_t images_previews_downloads;
    browser_list_t browsers;
    db_t* db;
    jobs_t* jobs;
    net_t* net;
    game_ptr_dict_t games;
    settings_t* settings;
    cookie_dict_t cookies;
    label_list_t labels;
    tab_list_t tabs;
    // Waiting for the gui to show them
    msgbox_ptr_list_t msgboxes;
    app_exe_missing_list_t exes_missing;
    app_import_list_t imports;
    app_window_request_list_t window_requests;
    app_launches_t* launches;
    // Found when first needed like Python, empty where Wine isn't supported
    wine_runner_array_t wine_runners;
    bool wine_loaded;
    job_t* wine_refresh;
    // Opens files, folders and URIs with their default app, tests point it elsewhere
    const char* open_util;
    // D-Bus address for desktop notifications, NULL for the session bus, empty to disable them
    const char* notify_bus;
    // Set by the gui, RenPy games are launched with X11 when native Wayland would be worse
    bool display_wayland;
    bool display_wayland_decorations;
    // Read at start like Python, the entry is at autostart_path which tests point elsewhere
    bool start_with_system;
    plat_path_t* autostart_path;
    m_string_t autostart_cmd;
    app_refresh_t refresh;
    // Running while rpc_enabled, on rpc_port which tests and --rpc-port change
    rpc_t* rpc;
    uint16_t rpc_port;
    // Set by the gui, webviews open centered on its window like Python. No size when unknown.
    int32_t window_x;
    int32_t window_y;
    int32_t window_width;
    int32_t window_height;
    // Set by the gui, captchas are only asked about while the window is shown, like Python
    bool window_hidden;
    // Made temp files this session, which are cleaned up at exit
    bool temp_files;
    // F95zone itself, tests point it to a local server
    const char* f95zone_host;
    app_f95zone_t* f95zone;
    app_search_t* search;
    app_ddl_t* ddl;
    // RPDL itself, tests point it to a local server
    const char* rpdl_host;
    app_rpdl_t* rpdl;
    // The integrated browser, NULL for the one next to the executable, tests point it elsewhere
    const char* webview_exe;
    // Closed with the app unless detached
    app_webview_array_t webviews;
    // In the order they were added, like Python's dict
    app_download_ptr_array_t downloads;

    // Bumped whenever games change in a way that views built from them need to know about
    uint32_t games_generation;
} app_t;

// NULL with why in error if there is no home dir to put it in
plat_path_t* app_default_data_dir(m_string_ptr error);
// Used when the downloads dir setting is unset
plat_path_t* app_default_downloads_dir();

typedef struct app_lock_t app_lock_t;

// Only one instance can use the data dir at a time. NULL if another one is, or with why in error if
// it can't be locked. Python's lock is also taken unless NULL, or skipped if it can't be opened.
app_lock_t* app_lock(plat_path_t* data_dir, const char* python_lock, m_string_ptr error);
void app_unlock(app_lock_t* lock);
// NULL if the app can't start, with why in error for the user if it's not NULL
app_t* app_init(plat_path_t* data_dir, m_string_ptr error);
void app_free(app_t* app);

// Takes ownership of msgbox
void app_msgbox_push(app_t* app, msgbox_t* msgbox);
// Gives ownership to the caller, NULL if there are none
msgbox_t* app_msgbox_pop(app_t* app);

void app_setting_changed(app_t* app, db_settings_column_t column);

typedef enum {
    APP_REFRESH_FULL = 1 << 0,
    APP_REFRESH_ARCHIVED = 1 << 1,
    APP_REFRESH_COMPLETED = 1 << 2,
    // Without the notifications check that follows when the settings want it
    APP_REFRESH_NO_NOTIFS = 1 << 3,
} app_refresh_flags_t;

// Checks the games with the F95Checker Cache API, or the whole library without the ones the
// settings leave out when count is 0, unless forced by the archived and completed flags. Full
// checks every game instead of only changed ones. False if a refresh is already running.
bool app_refresh(app_t* app, game_t* const* games, size_t count, app_refresh_flags_t flags);
void app_refresh_cancel(app_t* app);
// Python's check_notifs() on its own, as a refresh. False if a refresh is already running.
bool app_notifs_check(app_t* app);

// Like Python, false until the covers have been found
bool app_game_image_missing(app_t* app, const game_t* game);
// NULL without one, caller frees it
plat_path_t* app_game_cover_path(app_t* app, game_id_t id);
// Changes whenever the cover does
uint32_t app_game_cover_version(app_t* app, game_id_t id);
// Replaces it right away like Python's set_image_sync(), size 0 removes it
bool app_game_set_cover(app_t* app, game_t* game, const void* data, size_t size);
// Where its texture compressed cache is or would be, caller frees it
plat_path_t* app_game_cache_path(app_t* app, game_id_t id, tex_compress_t format);
// Deletes the other files of its cover, for compress replace
void app_game_cover_keep_only(app_t* app, game_id_t id, const char* name);
// Why it couldn't be compressed, NULL if it could. Shown in place of the cover like Python.
const char* app_game_cover_error(app_t* app, game_id_t id);

// What compressing images does with the current settings
images_compress_settings_t app_images_compress_settings(app_t* app);
// Queues every cover and preview left to compress with the current settings, after they change
void app_images_compress_all(app_t* app);
// Moves it to the front of the queue, for covers being shown
void app_images_compress_first(app_t* app, game_id_t id);
// Same for a preview by its file name, which is queued if it isn't yet
void app_images_compress_preview_first(app_t* app, game_id_t id, const char* file);
// Covers and previews left to compress, 0 if none
size_t app_images_compressing(app_t* app);

typedef struct {
    m_string_t url;
    // Empty until downloaded
    m_string_t file;
    // Why it couldn't be downloaded
    m_string_t error;
    struct app_image_download_t* download;
    app_previews_t* previews;
} app_preview_t;
M_ARRAY_DEF(app_preview_ptr_array, app_preview_t*, M_PTR_OPLIST)
#define M_OPL_app_preview_ptr_array_t() M_ARRAY_OPLIST(app_preview_ptr_array, M_PTR_OPLIST)

struct app_previews_t {
    game_id_t id;
    // Empty until the files on disk are found
    app_preview_ptr_array_t items;
    // Of the game when loaded, a refresh can change them
    m_string_list_t urls;
    // Finding the files or downloading
    bool loading;
    job_t* scan;
    size_t pending;
    // Freed once nothing is pending
    bool unloaded;
};

// Finds the downloaded previews and downloads the rest, like Python when the info popup opens.
// Nothing if they're loaded, loaded again if the urls of the game changed since, unlike Python, and
// unloaded if it has none.
void app_previews_load(app_t* app, game_t* game);
// Cancels downloads and forgets them, keeping the files
void app_previews_unload(app_t* app, game_id_t id);
// NULL unless loaded
const app_previews_t* app_game_previews(app_t* app, game_id_t id);
// NULL unless downloaded, caller frees it
plat_path_t* app_game_preview_path(app_t* app, game_id_t id, size_t index);
// Where the texture compressed cache of a downloaded preview is or would be, NULL unless
// downloaded, caller frees it
plat_path_t* app_game_preview_cache_path(
    app_t* app,
    game_id_t id,
    size_t index,
    tex_compress_t format);
// Deletes the other files of a downloaded preview, which is then shown from keep
void app_game_preview_keep_only(app_t* app, game_id_t id, const char* file, const char* keep);

// What's running in the background, like Python's text in place of the watermark. False with
// nothing to show.
bool app_status_text(app_t* app, m_string_ptr out);

// Valid until its done function runs
typedef struct app_image_download_t app_image_download_t;
// Error is NULL on success and owned by the callee, always NULL when cancelled
typedef void (*app_image_download_done_t)(
    app_t* app,
    app_image_download_t* download,
    void* ctx,
    msgbox_t* error,
    bool cancelled);
// Saves it as the game's cover and its final url as image_url, which is "dead" or "blocked" when
// it's gone, like Python. Also counted in limit when given.
app_image_download_t* app_image_download(
    app_t* app,
    game_id_t id,
    const char* url,
    net_limit_t* limit,
    app_image_download_done_t done,
    void* ctx);
void app_image_download_cancel(app_image_download_t* download);
// Once the user has seen them
void app_refresh_updates_clear(app_t* app);

// Reads an exported bookmarks HTML or an .url shortcut file in the background, the threads found
// end up in app->imports
void app_import_bookmarks(app_t* app, const char* path);
void app_import_url_shortcut(app_t* app, const char* path);
// Python's import_f95_watched() and import_f95_bookmarks(), as a refresh after checking the login.
// False if a refresh is already running.
bool app_import_f95zone(app_t* app, bool bookmarks);

// Starts or stops the server for the browser extensions to match rpc_enabled, telling the user
// when it can't start like Python
void app_rpc_update(app_t* app);

// Logs out of F95zone
void app_cookies_clear(app_t* app);

// Negative id creates a custom game with the next free custom id
game_t* app_game_create(app_t* app, game_id_t id);
void app_game_changed(app_t* app, game_t* game, db_games_column_t column);
void app_game_delete(app_t* app, game_t* game);
// Applies the settings for added games, like adding threads does
game_t* app_game_create_custom(app_t* app);
// Gets a new custom id and drops the downloads, like Python
void app_game_make_custom(app_t* app, game_t* game);
// Takes the id from the thread in its url, returns why it can't or NULL if it worked
const char* app_game_make_f95zone(app_t* app, game_t* game);
// NULL for the first tab
void app_games_move_to_tab(app_t* app, game_t* const* games, size_t count, tab_ptr tab);
// Threads already in the library are skipped, the names of the added and duplicate games are
// appended to the lists
void app_games_add_threads(
    app_t* app,
    f95zone_thread_match_array_ptr threads,
    m_string_list_ptr added,
    m_string_list_ptr dupes);
// Summary of app_games_add_threads()
msgbox_t* app_games_added_msgbox(m_string_list_ptr added, m_string_list_ptr dupes);
// Arguments can be NULL for none
void app_game_add_timeline_event(
    app_t* app,
    game_t* game,
    game_timeline_event_type_t type,
    m_string_list_ptr arguments);

// The default exe dir for this os, NULL when unset
const char* app_exe_base(app_t* app);
// Like Python, also when launching or opening folders and after the default exe dir changes
void app_game_exes_validate(app_t* app, game_t* game);
void app_games_exes_validate(app_t* app);
// Installing marks the latest version with a timeline event
void app_game_set_installed(app_t* app, game_t* game, bool installed);
// Stored relative to the default exe dir when inside it, installs the latest version like Python
void app_game_exe_add(app_t* app, game_t* game, const char* executable);
void app_game_exe_remove(app_t* app, game_t* game, const char* executable);
void app_game_exes_clear(app_t* app, game_t* game);

// Like Python's launch_game() for one executable, in the background. Missing executables are
// reported through app->exes_missing.
void app_game_launch(app_t* app, game_t* game, const char* executable);
app_launch_state_t app_game_launch_state(app_t* app, game_id_t id);
// Including the time of the running session
float64_t app_game_playtime(app_t* app, const game_t* game);
// Like Python's open_game_folder() for one executable
void app_game_open_folder(app_t* app, game_t* game, const char* executable);
// With the browser from the settings. F95zone pages are saved and opened from a temp file when
// browser_html is on, like Python.
void app_open_webpage(app_t* app, const char* url);
// Opens the folder with the browser extension packages, like Python's Chrome extension popup
void app_browser_extensions_open(app_t* app);

// Time based work, called often by the gui
void app_tick(app_t* app);

// Called once on the main thread, also when cancelled. The response is freed after this returns.
typedef void (*app_f95zone_done_t)(app_t* app, void* ctx, net_response_t* response);

typedef struct {
    net_method_t method;
    const char* url;
    const net_header_t* headers;
    size_t headers_count;
    const void* body;
    size_t body_size;
    // Cancelled by app_refresh_cancel(), for the requests of refresh tasks
    bool refresh;
    app_f95zone_done_t done;
    void* ctx;
} app_f95zone_params_t;

// Like Python's request(): with the F95zone cookies, the forum and its ratelimit, the user agent
// of the integrated browser and the captcha prompt for forum pages, retrying ratelimited ones
app_f95zone_request_t* app_f95zone_request(app_t* app, const app_f95zone_params_t* params);
void app_f95zone_cancel(app_t* app, app_f95zone_request_t* request);
// Waiting for the F95zone ratelimit or retrying after hitting it, for the status text
bool app_f95zone_ratelimited(app_t* app);

// Asking whether to solve a captcha, 0 when not, otherwise an id for app_f95zone_captcha_answer()
uint32_t app_f95zone_captcha_prompt(app_t* app);
void app_f95zone_captcha_answer(app_t* app, uint32_t prompt, bool solve);

typedef enum : uint8_t {
    APP_F95ZONE_LOGIN_OK,
    APP_F95ZONE_LOGIN_FAILED,
    // The user was told why
    APP_F95ZONE_LOGIN_ERROR,
    // With the refresh it was for, or quitting
    APP_F95ZONE_LOGIN_CANCELLED,
} app_f95zone_login_t;

typedef void (*app_f95zone_login_done_t)(app_t* app, void* ctx, app_f95zone_login_t result);

// Python's login(), the login window until a new xf_user cookie is set. Only one at a time, others
// wait for it. Refresh ones are cancelled by app_refresh_cancel(), which closes the window when
// nothing else waits for it.
void app_f95zone_login(app_t* app, bool refresh, app_f95zone_login_done_t done, void* ctx);
// Python's assert_login(), checks the login and logs in if needed
void app_f95zone_assert_login(app_t* app, bool refresh, app_f95zone_login_done_t done, void* ctx);
typedef enum : uint8_t {
    APP_SEARCH_NONE,
    APP_SEARCH_RUNNING,
    APP_SEARCH_DONE,
    // Latest Updates wants a login, which wasn't done
    APP_SEARCH_LOGIN,
    // The user was told why
    APP_SEARCH_FAILED,
} app_search_state_t;

typedef enum : uint8_t {
    APP_SEARCH_GAMES,
    APP_SEARCH_COMICS,
    APP_SEARCH_ANIMATIONS,
    APP_SEARCH_ASSETS,
    _APP_SEARCH_CATEGORY_MAX,
} app_search_category_t;

// Python's latest_updates_search() with the query sanitized first, logging in when Latest Updates
// wants it and do_login is set. Replaces the last search.
void app_search(
    app_t* app,
    app_search_category_t category,
    bool creator,
    const char* query,
    bool do_login);
// Of the last search, the results are valid until the next one
app_search_state_t app_search_state(app_t* app);
// What was really searched for
const char* app_search_query(app_t* app);
const f95zone_search_result_array_t* app_search_results(app_t* app);

typedef enum : uint8_t {
    APP_DDL_NONE,
    APP_DDL_LOADING,
    APP_DDL_DONE,
    // Can't be used, app_ddl_message() says why
    APP_DDL_MESSAGE,
    // The user was told why
    APP_DDL_FAILED,
    // It needed a login which wasn't done, Python closes the popup then
    APP_DDL_CLOSED,
} app_ddl_state_t;

// Python's ddl_file_list() for a thread, logging in once if needed. Replaces the last list.
void app_ddl_list(app_t* app, game_id_t id);
app_ddl_state_t app_ddl_state(app_t* app);
const char* app_ddl_message(app_t* app);
// Of the last list, valid until the next one
const f95zone_ddl_section_array_t* app_ddl_sections(app_t* app);

// The url is NULL when it failed, the user was told why
typedef void (
    *app_ddl_link_done_t)(app_t* app, void* ctx, const char* url, const cookie_dict_t cookies);
// Python's ddl_file_link() for a file of the last list
void app_ddl_link(app_t* app, const f95zone_ddl_file_t* file, app_ddl_link_done_t done, void* ctx);
// Opens the link of a file of the last list in the browser
void app_ddl_open(app_t* app, const f95zone_ddl_file_t* file);
// Python's id of the download of a file
void app_ddl_download_id(game_id_t id, const f95zone_ddl_file_t* file, m_string_ptr out);
// Downloads a file of the last list into a folder for the game, like Python
void app_ddl_download(app_t* app, const game_t* game, const f95zone_ddl_file_t* file);

typedef enum : uint8_t {
    APP_RPDL_SEARCH_NONE,
    APP_RPDL_SEARCH_RUNNING,
    APP_RPDL_SEARCH_DONE,
    // The user was told why
    APP_RPDL_SEARCH_FAILED,
} app_rpdl_search_state_t;

// Python's torrent_search(), replacing the last search
void app_rpdl_search(app_t* app, const char* query);
app_rpdl_search_state_t app_rpdl_search_state(app_t* app);
// Valid until the next search
const rpdl_torrent_array_t* app_rpdl_search_results(app_t* app);
// Webpage of a torrent
void app_rpdl_torrent_page(app_t* app, int64_t id, m_string_ptr out);
// Python's save_torrent_file() into the downloads folder, or open_torrent_file() from a temp file,
// logging in when needed. The torrent is opened with the default app.
void app_rpdl_torrent(app_t* app, int64_t id, bool save);

// Asking to log in or register, 0 when not, otherwise an id that changes for each time it asks
uint32_t app_rpdl_login_prompt(app_t* app);
// With the username and password in the settings, closing the prompt once logged in
void app_rpdl_login_submit(app_t* app);
void app_rpdl_register_submit(app_t* app, const char* confirm_password);
// Gives up on what needed the login
void app_rpdl_login_cancel(app_t* app);
// Waiting for a login or registration
bool app_rpdl_login_busy(app_t* app);
// Why the last login or registration failed, empty if it didn't
const char* app_rpdl_login_message(app_t* app);
const char* app_rpdl_register_message(app_t* app);
// Registered since the last call, for showing the login again like Python
bool app_rpdl_registered(app_t* app);

// Replaces all cookies, like Python's db.update_cookies()
void app_cookies_set(app_t* app, const cookie_dict_t cookies);

// Like Python's webview.start(), fills in the settings, centers it on the window when it has a
// size, and adds the F95zone cookies if asked. Callback can be NULL. NULL with error set if it
// couldn't be started.
webview_t* app_webview_start(
    app_t* app,
    webview_params_t* params,
    bool f95zone_cookies,
    webview_callback_t callback,
    void* ctx,
    m_string_ptr error);

// Closes one from app_webview_start(), no more callbacks come for it
void app_webview_close(app_t* app, webview_t* webview);

// Where downloads go, the setting or the default. Caller frees it.
plat_path_t* app_downloads_dir(app_t* app);
// Python's FileDownload, preparing until started. NULL if one with this id is already there.
app_download_t* app_download_add(
    app_t* app,
    const char* id,
    const char* name,
    plat_path_t* path,
    int32_t path_nest_level,
    const char* sha1);
// NULL if there's none
app_download_t* app_download_find(app_t* app, const char* id);
// Python's download_file(): downloads with the cookies, resuming when the transfer is cut short,
// then verifies and extracts it if the settings want it
void app_download_start(
    app_t* app,
    app_download_t* download,
    const char* url,
    const cookie_dict_t cookies);
// While downloading
void app_download_stop(app_t* app, app_download_t* download);
// Once stopped, deletes the files and starts again
void app_download_retry(app_t* app, app_download_t* download);
// Once stopped, deletes the files and forgets it
void app_download_delete(app_t* app, app_download_t* download);
// Forgets it, keeping the files. Once stopped, or while preparing to give up on starting it.
void app_download_remove(app_t* app, app_download_t* download);
// Stopped with an error or less data than expected, like Python
bool app_download_failed(const app_download_t* download);
// Bytes per second over the last few seconds while downloading
float64_t app_download_speed(const app_download_t* download);
// The file, or with folder where it was extracted or the folder it's in
void app_download_open(app_t* app, app_download_t* download, bool folder);

bool app_autostart_supported();
// Writes or removes the autostart entry, false with an error message if that failed
bool app_start_with_system(app_t* app, bool enabled);
// Reads whether the entry is there again, after pointing autostart_path elsewhere
void app_autostart_reload(app_t* app);

// Finds the Wine runners in the background, nothing if already looking
void app_wine_refresh(app_t* app);
// Where Wine prefixes go
void app_wine_prefix_root(app_t* app, m_string_ptr out);
// Running %command% with the runner, in a prefix for the name like Python does for each type
void app_wine_wrapper(app_t* app, const wine_runner_t* runner, const char* name, m_string_ptr out);

tab_ptr app_tab_create(app_t* app);
void app_tab_changed(app_t* app, tab_ptr tab, db_tabs_column_t column);
void app_tab_move_after(app_t* app, tab_ptr tab, tab_ptr after);
void app_tab_delete(app_t* app, tab_ptr tab);
void app_tabs_update_positions(app_t* app);

label_ptr app_label_create(app_t* app);
void app_label_changed(app_t* app, label_ptr label, db_labels_column_t column);
void app_label_move_after(app_t* app, label_ptr label, label_ptr after);
void app_label_delete(app_t* app, label_ptr label);
// Keeps the game's labels in position order, does nothing if it already has it
void app_game_label_add(app_t* app, game_t* game, label_ptr label);
void app_game_label_remove(app_t* app, game_t* game, label_ptr label);
bool app_game_label_has(game_t* game, label_ptr label);
void app_labels_update_positions(app_t* app);
