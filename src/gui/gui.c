#include "gui.h"

#include "backend.h"
#include "background.h"
#include "icons.h"
#include "images.h"
#include "notify.h"
#include "tray.h"
#include "ui/ui.h"
#include "window.h"

#define PFX "Gui"

// Frames taking longer than this many refreshes of the display, not counting the wait for the
// swapchain, are logged with how long each part took
#define GUI_SLOW_FRAME_REFRESHES 2

typedef enum {
    GUI_FRAME_EVENTS,
    GUI_FRAME_RUN,
    GUI_FRAME_APP,
    GUI_FRAME_TICKS,
    GUI_FRAME_NEW,
    GUI_FRAME_DRAW,
    GUI_FRAME_RENDER,
    GUI_FRAME_IMAGES,
    _GUI_FRAME_MAX,
} gui_frame_part_t;

static const char* const gui_frame_parts[_GUI_FRAME_MAX] = {
    [GUI_FRAME_EVENTS] = "events",
    [GUI_FRAME_RUN] = "callbacks",
    [GUI_FRAME_APP] = "app",
    [GUI_FRAME_TICKS] = "ui/background/tray",
    [GUI_FRAME_NEW] = "new frame",
    [GUI_FRAME_DRAW] = "draw",
    [GUI_FRAME_RENDER] = "render",
    [GUI_FRAME_IMAGES] = "images",
};

typedef struct {
    uint64_t parts[_GUI_FRAME_MAX];
    uint64_t last;
    uint64_t pump;
    uint32_t events;
} gui_frame_t;

static void gui_frame_part(gui_frame_t* frame, gui_frame_part_t part) {
    const uint64_t now = SDL_GetTicksNS();
    frame->parts[part] = now - frame->last;
    frame->last = now;
}

static void gui_frame_log(gui_t* gui, const gui_frame_t* frame, uint64_t start, uint64_t swapchain) {
    const uint64_t total = frame->last - start - swapchain;
    if(total < GUI_SLOW_FRAME_REFRESHES * gui_window_frame_ns(gui->window_state.refresh_rate)) {
        return;
    }
    char parts[256];
    size_t len = 0;
    for(size_t i = 0; i < _GUI_FRAME_MAX; i++) {
        len += (size_t)snprintf(
            parts + len,
            sizeof(parts) - MIN(len, sizeof(parts)),
            "%s%s %.1f",
            i > 0 ? ", " : "",
            gui_frame_parts[i],
            (double)frame->parts[i] / SDL_NS_PER_MS);
        len = MIN(len, sizeof(parts) - 1);
    }
    PLAT_LOG_D(
        PFX,
        "Slow frame %d took %.1f ms, plus %.1f ms waiting for the swapchain: %s (ms), SDL pumped "
        "%" PRIu32 " events in %.1f ms",
        ImGui_GetFrameCount(),
        (double)total / SDL_NS_PER_MS,
        (double)swapchain / SDL_NS_PER_MS,
        parts,
        frame->events,
        (double)frame->pump / SDL_NS_PER_MS);
}

// Overrides the style settings without saving them, like Python
static void gui_load_styles_toml(gui_t* gui) {
    plat_path_t* path = plat_path_dup(gui->app->data_dir);
    plat_path_join(path, "styles.toml");
    m_string_t toml;
    m_string_init(toml);
    if(plat_path_is_file(path) && plat_path_read_text(path, toml)) {
        if(settings_style_load_toml(gui->app->settings, m_string_get_cstr(toml))) {
            PLAT_LOG_D(PFX, "Loaded styles from %s", plat_path_cstr(path));
        } else {
            PLAT_LOG_W(PFX, "Ignoring invalid %s", plat_path_cstr(path));
        }
    }
    m_string_clear(toml);
    plat_path_free(path);
}

static void gui_window_requests(gui_t* gui) {
    while(!app_window_request_list_empty_p(gui->app->window_requests)) {
        app_window_request_t request;
        app_window_request_list_pop_front(&request, gui->app->window_requests);
        switch(request) {
        case APP_WINDOW_SHOW:
            gui_window_show(gui);
            break;
        case APP_WINDOW_HIDE:
            gui_window_hide(gui);
            break;
        case APP_WINDOW_REFRESH_STYLES:
            gui_load_styles_toml(gui);
            gui_ui_apply_styles(gui);
            break;
        }
    }
}

gui_t* gui_init(app_t* app, m_string_ptr error) {
    PLAT_LOG_D(PFX, "Initializing...");
    gui_t* gui = malloc(sizeof(gui_t));
    gui->app = app;
    gui->should_close = false;
    gui->background_mode = gui->app->settings->start_in_background;
    gui->bg_state.paused = false;
    gui->bg_state.refresh_time = 0;
    gui->bg_state.notifs_time = 0;
    gui->notify = NULL;
    gui->notify_unavailable = false;

    if(!gui_backend_init(gui, error)) {
        free(gui);
        return NULL;
    }

    gui_icons_init(gui);

    if(!gui_tray_init(gui) && gui->background_mode) {
        PLAT_LOG_W(PFX, "Not starting in background mode without a tray");
        gui->background_mode = false;
    }

    if(!gui_window_init(gui, error)) {
        gui_tray_free(gui);
        gui_icons_free(gui);
        gui_backend_free(gui);
        free(gui);
        return NULL;
    }

    gui_ui_init(gui);
    gui_images_init(gui);

    gui_load_styles_toml(gui);
    gui_ui_apply_styles(gui);

    PLAT_LOG_D(PFX, "Initialized%s", gui->background_mode ? " in background mode" : "");
    if(!gui->background_mode && gui->app->settings->start_refresh) {
        gui_refresh(gui, NULL, 0, 0);
    }
    return gui;
}

bool gui_should_close(gui_t* gui) {
    return gui->should_close;
}

void gui_tick(gui_t* gui) {
    const uint64_t start = SDL_GetTicksNS();
    gui_frame_t frame = {.last = start};
    gui_backend_process_events(gui, &frame.pump, &frame.events);
    gui_frame_part(&frame, GUI_FRAME_EVENTS);
    if(gui->should_close) {
        return;
    }
    // Apply results from other threads before drawing, also while in background
    plat_run_tick();
    gui_frame_part(&frame, GUI_FRAME_RUN);
    gui_window_requests(gui);
    gui->app->window_hidden = gui->background_mode;
    app_tick(gui->app);
    gui_frame_part(&frame, GUI_FRAME_APP);
    gui->app->window_x = gui->window_state.screen_pos.x;
    gui->app->window_y = gui->window_state.screen_pos.y;
    SDL_GetWindowSize(gui->window, &gui->app->window_width, &gui->app->window_height);
    gui_ui_tick(gui);
    gui_background_tick(gui, time(NULL));
    gui_tray_update(gui);
    gui_frame_part(&frame, GUI_FRAME_TICKS);
    if(!gui_window_should_draw(gui)) {
        gui_images_unload_all(gui);
        gui_backend_wait_idle_time(gui);
        return;
    }
    gui_window_new_frame(gui);
    gui_frame_part(&frame, GUI_FRAME_NEW);
    gui_ui_draw(gui);
    gui_window_infinite_drag(gui);
    gui_frame_part(&frame, GUI_FRAME_DRAW);
    const uint64_t swapchain = gui_window_render(gui);
    gui_frame_part(&frame, GUI_FRAME_RENDER);
    frame.parts[GUI_FRAME_RENDER] -= swapchain;
    gui_images_tick(gui);
    gui_frame_part(&frame, GUI_FRAME_IMAGES);
    gui_frame_log(gui, &frame, start, swapchain);
}

void gui_free(gui_t* gui) {
    PLAT_LOG_D(PFX, "Freeing...");
    gui_notify_free(gui);
    gui_images_free(gui);
    gui_ui_free(gui);
    gui_window_free(gui);
    gui_tray_free(gui);
    gui_icons_free(gui);
    gui_backend_free(gui);
    free(gui);
}
