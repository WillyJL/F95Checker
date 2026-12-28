#pragma once

#include "_table.h"

#define _SETTINGS(__, COLUMN, RENAME)                                                           \
    COLUMN(__, _, .type = "INTEGER", .primary_key = true, .extra = "CHECK (_=0)")               \
    COLUMN(__, anim_compress_covers, .type = "INTEGER", .def = "2") /* ANIM_COMPRESS_AV1 */     \
    COLUMN(__, anim_compress_previews, .type = "INTEGER", .def = "2") /* ANIM_COMPRESS_AV1 */   \
    COLUMN(__, app_beta_updates, .type = "INTEGER", .def = "0")                                 \
    COLUMN(__, background_on_close, .type = "INTEGER", .def = "0")                              \
    COLUMN(__, bg_notifs_interval, .type = "INTEGER", .def = "15")                              \
    COLUMN(__, bg_refresh_interval, .type = "INTEGER", .def = "30")                             \
    COLUMN(__, browser_custom_arguments, .type = "TEXT", .def = "''")                           \
    COLUMN(__, browser_custom_executable, .type = "TEXT", .def = "''")                          \
    COLUMN(__, browser_html, .type = "INTEGER", .def = "0")                                     \
    COLUMN(__, browser_private, .type = "INTEGER", .def = "0")                                  \
    COLUMN(__, browser, .type = "INTEGER", .def = "0") /* BROWSER_HASH_INTEGRATED */            \
    COLUMN(__, cell_image_ratio, .type = "REAL", .def = "3.0")                                  \
    COLUMN(__, check_notifs, .type = "INTEGER", .def = "0")                                     \
    COLUMN(__, compact_timeline, .type = "INTEGER", .def = "0")                                 \
    COLUMN(__, confirm_on_remove, .type = "INTEGER", .def = "1")                                \
    COLUMN(__, copy_urls_as_bbcode, .type = "INTEGER", .def = "0")                              \
    COLUMN(__, datestamp_format, .type = "TEXT", .def = "'%b %d, %Y'")                          \
    COLUMN(__, default_exe_dir, .type = "TEXT", .def = "'{}'")                                  \
    COLUMN(__, default_launch_wrapper, .type = "TEXT", .def = "'{}'")                           \
    COLUMN(__, default_tab_is_new, .type = "INTEGER", .def = "0")                               \
    COLUMN(__, display_mode, .type = "INTEGER", .def = "1") /* DISPLAY_MODE_LIST */             \
    COLUMN(__, display_tab, .type = "INTEGER", .def = "NULL")                                   \
    COLUMN(__, downloads_dir, .type = "TEXT", .def = "'{}'")                                    \
    COLUMN(__, downloads_extract, .type = "INTEGER", .def = "1")                                \
    COLUMN(__, ext_background_add, .type = "INTEGER", .def = "1")                               \
    COLUMN(__, ext_highlight_tags, .type = "INTEGER", .def = "1")                               \
    COLUMN(__, ext_icon_glow, .type = "INTEGER", .def = "1")                                    \
    COLUMN(__, filter_all_tabs, .type = "INTEGER", .def = "0")                                  \
    COLUMN(__, fit_images, .type = "INTEGER", .def = "0")                                       \
    COLUMN(__, github_token, .type = "TEXT", .def = "''")                                       \
    COLUMN(__, grid_columns, .type = "INTEGER", .def = "3")                                     \
    COLUMN(__, hidden_timeline_events, .type = "TEXT", .def = "'[]'")                           \
    COLUMN(__, hide_empty_tabs, .type = "INTEGER", .def = "0")                                  \
    COLUMN(__, highlight_tags, .type = "INTEGER", .def = "1")                                   \
    COLUMN(__, ignore_semaphore_timeouts, .type = "INTEGER", .def = "0")                        \
    COLUMN(__, image_io_threads, .type = "INTEGER", .def = "4")                                 \
    COLUMN(__, image_decode_threads, .type = "INTEGER", .def = "3")                             \
    COLUMN(__, image_decode_gif_max, .type = "INTEGER", .def = "2")                             \
    COLUMN(__, independent_tab_views, .type = "INTEGER", .def = "0")                            \
    COLUMN(__, insecure_ssl, .type = "INTEGER", .def = "0")                                     \
    COLUMN(__, interface_scaling, .type = "REAL", .def = "1.0")                                 \
    COLUMN(__, last_successful_refresh, .type = "INTEGER", .def = "0")                          \
    COLUMN(__, manual_sort_list, .type = "TEXT", .def = "'[]'")                                 \
    COLUMN(__, mark_installed_after_add, .type = "INTEGER", .def = "0")                         \
    COLUMN(__, max_connections, .type = "INTEGER", .def = "10")                                 \
    COLUMN(__, max_retries, .type = "INTEGER", .def = "2")                                      \
    COLUMN(__, notifs_show_update_banner, .type = "INTEGER", .def = "1")                        \
    COLUMN(__, play_gifs, .type = "INTEGER", .def = "1")                                        \
    COLUMN(__, play_gifs_unfocused, .type = "INTEGER", .def = "0")                              \
    COLUMN(__, preload_nearby_images, .type = "INTEGER", .def = "0")                            \
    COLUMN(__, previews_enabled, .type = "INTEGER", .def = "0")                                 \
    COLUMN(__, previews_height, .type = "INTEGER", .def = "200")                                \
    COLUMN(__, proxy_type, .type = "INTEGER", .def = "1") /* PROXY_TYPE_DISABLED */             \
    COLUMN(__, proxy_host, .type = "TEXT", .def = "''")                                         \
    COLUMN(__, proxy_port, .type = "INTEGER", .def = "8080")                                    \
    COLUMN(__, proxy_username, .type = "TEXT", .def = "''")                                     \
    COLUMN(__, proxy_password, .type = "TEXT", .def = "''")                                     \
    COLUMN(__, quick_filters, .type = "INTEGER", .def = "1")                                    \
    COLUMN(__, refresh_archived_games, .type = "INTEGER", .def = "1")                           \
    COLUMN(__, refresh_completed_games, .type = "INTEGER", .def = "1")                          \
    COLUMN(__, request_timeout, .type = "INTEGER", .def = "30")                                 \
    COLUMN(__, rpc_enabled, .type = "INTEGER", .def = "1")                                      \
    COLUMN(__, rpdl_password, .type = "TEXT", .def = "''")                                      \
    COLUMN(__, rpdl_token, .type = "TEXT", .def = "''")                                         \
    COLUMN(__, rpdl_username, .type = "TEXT", .def = "''")                                      \
    COLUMN(__, scroll_amount, .type = "REAL", .def = "1.0")                                     \
    COLUMN(__, scroll_smooth, .type = "INTEGER", .def = "1")                                    \
    COLUMN(__, scroll_smooth_speed, .type = "REAL", .def = "8.0")                               \
    COLUMN(__, select_executable_after_add, .type = "INTEGER", .def = "0")                      \
    COLUMN(__, show_remove_btn, .type = "INTEGER", .def = "0")                                  \
    COLUMN(__, software_webview, .type = "INTEGER", .def = "0")                                 \
    COLUMN(__, start_in_background, .type = "INTEGER", .def = "0")                              \
    COLUMN(__, start_refresh, .type = "INTEGER", .def = "0")                                    \
    COLUMN(__, style_accent, .type = "TEXT", .def = DB_DEF_TEXT(SETTINGS_DEF_STYLE_ACCENT))     \
    COLUMN(__, style_alt_bg, .type = "TEXT", .def = DB_DEF_TEXT(SETTINGS_DEF_STYLE_ALT_BG))     \
    COLUMN(__, style_bg, .type = "TEXT", .def = DB_DEF_TEXT(SETTINGS_DEF_STYLE_BG))             \
    COLUMN(__, style_border, .type = "TEXT", .def = DB_DEF_TEXT(SETTINGS_DEF_STYLE_BORDER))     \
    COLUMN(                                                                                     \
        __,                                                                                     \
        style_corner_radius,                                                                    \
        .type = "INTEGER",                                                                      \
        .def = DB_DEF_INT(SETTINGS_DEF_STYLE_CORNERS))                                          \
    COLUMN(__, style_text, .type = "TEXT", .def = DB_DEF_TEXT(SETTINGS_DEF_STYLE_TEXT))         \
    COLUMN(__, style_text_dim, .type = "TEXT", .def = DB_DEF_TEXT(SETTINGS_DEF_STYLE_TEXT_DIM)) \
    COLUMN(__, table_header_outside_list, .type = "INTEGER", .def = "1")                        \
    COLUMN(__, tags_highlights, .type = "TEXT", .def = "'{}'")                                  \
    COLUMN(__, tex_compress, .type = "INTEGER", .def = "1") /* TEX_COMPRESS_DISABLED */         \
    COLUMN(__, tex_compress_covers, .type = "INTEGER", .def = "1")                              \
    COLUMN(__, tex_compress_previews, .type = "INTEGER", .def = "0")                            \
    COLUMN(__, tex_compress_replace, .type = "INTEGER", .def = "0")                             \
    COLUMN(__, timestamp_format, .type = "TEXT", .def = "'%d/%m/%Y %H:%M'")                     \
    COLUMN(__, unload_offscreen_images, .type = "INTEGER", .def = "1")                          \
    COLUMN(__, vsync, .type = "INTEGER", .def = "1")                                            \
    COLUMN(__, weighted_score, .type = "INTEGER", .def = "0")                                   \
    COLUMN(__, wine_extra_runners_dirs, .type = "TEXT", .def = "'{}'")                          \
    COLUMN(__, wine_prefixes_dir, .type = "TEXT", .def = "'{}'")                                \
    COLUMN(__, zoom_area, .type = "INTEGER", .def = "50")                                       \
    COLUMN(__, zoom_enabled, .type = "INTEGER", .def = "1")                                     \
    COLUMN(__, zoom_times, .type = "REAL", .def = "4.0")                                        \
    RENAME(__, grid_image_ratio, cell_image_ratio)                                              \
    RENAME(__, minimize_on_close, background_on_close)                                          \
    RENAME(__, start_in_tray, start_in_background)                                              \
    RENAME(__, tray_notifs_interval, bg_notifs_interval)                                        \
    RENAME(__, tray_refresh_interval, bg_refresh_interval)                                      \
    RENAME(__, refresh_workers, max_connections)                                                \
    RENAME(__, vsync_ratio, vsync)
DB_TABLE_DECLARE(_SETTINGS, settings, SETTINGS)
