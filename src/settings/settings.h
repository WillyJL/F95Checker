#pragma once

#include <dcimgui/dcimgui.h>
#include <plat/plat.h>

#include "types.h"

#include "browser/browser.h"
#include "game/game.h"
#include "types/datetime.h"
#include "types/tab.h"

#define SETTINGS_DEF_STYLE_ACCENT   ("#d4202e")
#define SETTINGS_DEF_STYLE_ALT_BG   ("#101010")
#define SETTINGS_DEF_STYLE_BG       ("#0a0a0a")
#define SETTINGS_DEF_STYLE_BORDER   ("#454545")
#define SETTINGS_DEF_STYLE_CORNERS  (6)
#define SETTINGS_DEF_STYLE_TEXT     ("#ffffff")
#define SETTINGS_DEF_STYLE_TEXT_DIM ("#808080")

typedef struct {
    // FIXME: update from python version
    anim_compress_t anim_compress_covers;
    anim_compress_t anim_compress_previews;
    bool app_beta_updates;
    bool background_on_close;
    int32_t bg_notifs_interval;
    int32_t bg_refresh_interval;
    browser_ptr browser;
    m_string_t browser_custom_arguments;
    m_string_t browser_custom_executable;
    bool browser_html;
    bool browser_private;
    float32_t cell_image_ratio;
    bool check_notifs;
    bool compact_timeline;
    bool confirm_on_remove;
    bool copy_urls_as_bbcode;
    m_string_t datestamp_format;
    plat_path_t* default_exe_dir[_PLAT_OS_MAX];
    m_string_t default_launch_wrapper[_PLAT_OS_MAX][_GAME_TYPE_MAX];
    bool default_tab_is_new;
    display_mode_t display_mode;
    tab_ptr display_tab;
    plat_path_t* downloads_dir[_PLAT_OS_MAX];
    bool downloads_extract;
    bool ext_background_add;
    bool ext_highlight_tags;
    bool ext_icon_glow;
    bool filter_all_tabs;
    bool fit_images;
    m_string_t github_token;
    int32_t grid_columns;
    bool hidden_timeline_events[_GAME_TIMELINE_EVENT_MAX];
    bool hide_empty_tabs;
    bool highlight_tags;
    bool ignore_semaphore_timeouts;
    // Python's, kept for its sake. Images are read and decoded together by the decode threads.
    int32_t image_io_threads;
    int32_t image_decode_threads;
    int32_t image_decode_gif_max;
    bool independent_tab_views;
    bool insecure_ssl;
    float32_t interface_scaling;
    timestamp_t last_successful_refresh;
    game_ptr_array_t manual_sort_list;
    bool mark_installed_after_add;
    int32_t max_connections;
    int32_t max_retries;
    bool notifs_show_update_banner;
    bool play_gifs;
    bool play_gifs_unfocused;
    bool preload_nearby_images;
    bool previews_enabled;
    int32_t previews_height;
    proxy_type_t proxy_type;
    m_string_t proxy_host;
    int32_t proxy_port;
    m_string_t proxy_username;
    m_string_t proxy_password;
    bool quick_filters;
    bool refresh_archived_games;
    bool refresh_completed_games;
    int32_t request_timeout;
    bool rpc_enabled;
    m_string_t rpdl_password;
    m_string_t rpdl_token;
    m_string_t rpdl_username;
    float32_t scroll_amount;
    bool scroll_smooth;
    float32_t scroll_smooth_speed;
    bool select_executable_after_add;
    bool show_remove_btn;
    bool software_webview;
    bool start_in_background;
    bool start_refresh;
    ImColor4 style_accent;
    ImColor4 style_alt_bg;
    ImColor4 style_bg;
    ImColor4 style_border;
    int32_t style_corner_radius;
    ImColor4 style_text;
    ImColor4 style_text_dim;
    bool table_header_outside_list;
    tag_highlight_t tags_highlights[_GAME_TAG_MAX];
    tex_compress_t tex_compress;
    // Not in Python, which always compresses covers and never previews
    bool tex_compress_covers;
    bool tex_compress_previews;
    bool tex_compress_replace;
    m_string_t timestamp_format;
    bool unload_offscreen_images;
    bool vsync;
    bool weighted_score;
    m_string_list_t wine_extra_runners_dirs[_PLAT_OS_MAX];
    plat_path_t* wine_prefixes_dir[_PLAT_OS_MAX];
    int32_t zoom_area;
    bool zoom_enabled;
    float32_t zoom_times;

    game_id_array_t _manual_sort_list_temp;
} settings_t;

settings_t* settings_init();

void settings_after_games_load(settings_t* settings, game_ptr_dict_ptr games);

void settings_free(settings_t* settings);

// Like "#rrggbb" or "#rrggbbaa", false if invalid
bool settings_color_parse(const char* hex, ImColor4* out);
// Sets corner radius and colors to the defaults
void settings_style_defaults(settings_t* settings);
// Sets corner radius and colors from a styles.toml, missing ones to the defaults like Python. Only
// a subset of TOML is understood. False if invalid, then nothing is changed, where Python could
// have applied the values before the error.
bool settings_style_load_toml(settings_t* settings, const char* toml);
