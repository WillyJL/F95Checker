#pragma once

#include <dcimgui/dcimgui.h>
#include <fonts/mdi.h>
#include <plat/plat.h>
#include <SDL3/SDL.h>

#include "app/app.h"
#include "sysfont/sysfont.h"
#include "ui/popup.h"

// For C callbacks that Dear ImGui calls from C++ through the bindings' casts to its own types,
// which only differ from ours in the names of the structs. The function sanitizer compares the
// names and reports them.
#define GUI_IMGUI_CALLBACK __attribute__((no_sanitize("function")))

// Full width highlight over a row of a games view
typedef struct {
    float32_t min_y;
    float32_t max_y;
    ImU32 color;
} gui_row_highlight_t;
M_ARRAY_DEF(gui_row_highlight_array, gui_row_highlight_t, M_POD_OPLIST)
#define M_OPL_gui_row_highlight_array_t() M_ARRAY_OPLIST(gui_row_highlight_array, M_POD_OPLIST)

typedef struct gui_t {
    app_t* app;

    uint32_t wakeup_event;

    SDL_Tray* tray;
    SDL_TrayMenu* tray_menu;
    struct {
        SDL_TrayEntry* watermark;
        SDL_TrayEntry* next_refresh;
        SDL_TrayEntry* refresh_now;
        SDL_TrayEntry* toggle_pause;
        SDL_TrayEntry* toggle_gui;
        SDL_TrayEntry* quit;
    } tray_items;
    struct {
        m_string_t next_refresh_str;
        bool prev_bg;
        bool prev_paused;
        bool prev_refreshing;
        timestamp_t prev_refresh_time;
        // Of the refreshing animation, -1 when not shown
        int32_t prev_frame;
    } tray_state;

    struct {
        bool paused;
        // Of the next periodic refresh and notifications check, 0 until scheduled
        timestamp_t refresh_time;
        timestamp_t notifs_time;
    } bg_state;

    SDL_Window* window;
    SDL_GPUDevice* window_gpu;
    struct {
        ImVec2 scroll_energy;
        SDL_Point prev_size;
        // Last known while not minimized, hidden, maximized or fullscreen, to open with again
        SDL_Point screen_pos;
        SDL_Point windowed_size;
        bool maximized;
        // Whether the latest wheel event was a fraction of a notch, like the stream of small ones
        // from touchpads
        bool wheel_fractional;
        // Of the display it's on, 0 or less if unknown
        float32_t refresh_rate;
        // Dragging a value in relative mouse mode, so it goes on past the window and screen
        // edges: pos is where Dear ImGui is told the mouse is, start where the drag began
        bool infinite_drag;
        ImVec2 infinite_drag_pos;
        ImVec2 infinite_drag_start;
    } window_state;

    ImGuiIO* io;
    ImGuiStyle* style;

    struct {
        tab_ptr current_tab;
        tab_ptr dragging_tab;
        game_index_t game_index;
        bool need_game_index_rebuild;
        uint32_t game_index_generation;
        bool is_filtering;
        float32_t ghost_columns_enabled_count;
        bool columns_enabled[23];
        bool prev_manual_sort;
        game_selection_t selection;
        m_string_t add_box_text;
        // Replaces the watermark while something runs in the background
        m_string_t status_text;
        m_string_t settings_search;
        m_string_t icon_search;
        m_string_t tag_search;
        // Has thread links to add
        bool add_box_valid;
        // Drawn after the list, over the widgets in the rows
        gui_row_highlight_array_t row_highlights;
        // Clicked a game, acted on once released
        bool game_hitbox_click;
        // Its cover is shown on the refresh button, 0 for none
        game_id_t hovered_game;
        // The open one, if any
        struct gui_file_picker_t* file_picker;
        // Last refresh results shown
        uint32_t refresh_results_generation;
        uint32_t refresh_updates_generation;
        // Captcha prompt shown, 0 for none
        uint32_t captcha_prompt;
        // RPDL login prompt shown, 0 for none
        uint32_t rpdl_prompt;
        uint32_t notifs_generation;
        // Eased towards the progress of the running refresh
        float32_t refresh_ratio_smooth;
        // Smooth scrolling gives fractions of a step each frame, the whole steps go to zoom_area
        float32_t zoom_area_wheel;
        // Previews gallery of the info popup: dragged to scroll, its scrollbar dragged down to
        // resize it, like Python
        bool previews_dragging;
        bool previews_grabbing_scrollbar;
        bool previews_resizing;
        // Fullscreen viewer of the info popup, 0 is the cover and the previews come after it
        size_t viewer_index;
        float32_t viewer_zoom;
        bool viewer_open;
        // Went to another image during this touchpad swipe, and when it last scrolled
        bool viewer_swiped;
        plat_time_ms_t viewer_swipe_time;
        // Set by a popup's content to keep it open if weak this frame, like when the same click
        // or key closed something inside it
        bool popup_keep_weak;
        // Stays after a successful refresh until the bar fills up, in place of Python's half second
        // wait, so short refreshes don't cut the animation
        bool refresh_bar_shown;
        // Of the list or grid, restored after switching display mode
        float32_t scroll_percent;
        bool switched_display_mode;
        float32_t type_label_width;
        float32_t type_label_font_size;
        gui_popup_ptr_list_t popups;
        uint64_t popups_next_id;
        // Before any changes or scaling
        ImGuiStyle default_style;
    } ui_state;

    struct {
        ImFont* base;
        // Titles
        ImFont* bold;
        ImFont* big;
        ImFont* mono;
        // Mapped data is used by the fonts above
        sysfont_fallbacks_t fallbacks;
    } fonts;

    struct gui_images_t* images;

    struct {
        SDL_Surface* icon;
        SDL_Surface* logo;
        SDL_Surface* paused;
        SDL_Surface* refreshing[16];
    } icons;

    // Created when first needed
    struct notify_t* notify;
    bool notify_unavailable;
    m_string_t notify_icon;
    // Buttons of the last notifications sent, in the slot of their id until a newer one takes it
    struct gui_notify_sent_t* notify_sent[16];
    uint32_t notify_sent_id;

    bool should_close;
    bool background_mode;
} gui_t;

// NULL if the gui can't start, with why in error
gui_t* gui_init(app_t* app, m_string_ptr error);

bool gui_should_close(gui_t* gui);
void gui_tick(gui_t* gui);

void gui_free(gui_t* gui);

#define gui_perror(s) PLAT_LOG_E("Gui", "%s: %s", s, SDL_GetError())
