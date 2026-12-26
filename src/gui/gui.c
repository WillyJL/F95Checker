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

gui_t* gui_init(app_t* app) {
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

    if(!gui_backend_init(gui)) {
        free(gui);
        return NULL;
    }

    gui_icons_init(gui);

    if(!gui_tray_init(gui)) {
        gui_icons_free(gui);
        gui_backend_free(gui);
        free(gui);
        return NULL;
    }

    if(!gui_window_init(gui)) {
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
    gui_backend_process_events(gui);
    if(gui->should_close) {
        return;
    }
    // Apply results from other threads before drawing, also while in background
    plat_run_tick();
    gui_window_requests(gui);
    gui->app->window_hidden = gui->background_mode;
    app_tick(gui->app);
    gui->app->window_x = gui->window_state.screen_pos.x;
    gui->app->window_y = gui->window_state.screen_pos.y;
    SDL_GetWindowSize(gui->window, &gui->app->window_width, &gui->app->window_height);
    gui_ui_tick(gui);
    gui_background_tick(gui, time(NULL));
    gui_tray_update(gui);
    if(!gui_window_should_draw(gui)) {
        gui_images_unload_all(gui);
        gui_backend_wait_idle_time(gui);
        return;
    }
    gui_window_new_frame(gui);
    gui_ui_draw(gui);
    gui_window_render(gui);
    gui_images_tick(gui);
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
