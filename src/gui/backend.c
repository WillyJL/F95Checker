#include "backend.h"

#include "tray.h"
#include "wayland.h"
#include "window.h"

#define PFX "Gui"

// Runs on any thread
static void gui_backend_wakeup(void* ctx) {
    gui_t* gui = ctx;

    SDL_Event event = {.type = gui->wakeup_event};
    SDL_PushEvent(&event);
}

bool gui_backend_init(gui_t* gui, m_string_ptr error) {
    // From 2.0.18: Enable native IME.
#ifdef SDL_HINT_IME_SHOW_UI
    SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");
#endif

    // Prefer Wayland when available
    // SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland");

    if(!SDL_Init(SDL_INIT_VIDEO)) {
        gui_perror("SDL_Init()");

        if(strcmp(SDL_GetError(), "wayland not available") == 0) {
            PLAT_LOG_D(PFX, "Retrying with default video driver");
            SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
            if(!SDL_Init(SDL_INIT_VIDEO)) {
                gui_perror("SDL_Init()");
                m_string_printf(error, "Can't connect to the display: %s", SDL_GetError());
                return false;
            }
        } else {
            m_string_printf(error, "Can't connect to the display: %s", SDL_GetError());
            return false;
        }
    }

    PLAT_LOG_D(
        PFX,
        "SDL %d initialized, video driver '%s'",
        SDL_GetVersion(),
        SDL_GetCurrentVideoDriver());
    gui->app->display_wayland = strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0;
    gui->app->display_wayland_decorations = false;
    if(gui->app->display_wayland) {
        void* display = SDL_GetPointerProperty(
            SDL_GetGlobalProperties(),
            SDL_PROP_GLOBAL_VIDEO_WAYLAND_WL_DISPLAY_POINTER,
            NULL);
        gui->app->display_wayland_decorations = display != NULL &&
                                                gui_wayland_has_global(
                                                    display,
                                                    "zxdg_decoration_manager_v1");
        PLAT_LOG_D(
            PFX,
            "Wayland decoration protocol %s",
            gui->app->display_wayland_decorations ? "found" : "not found");
    }

    gui->wakeup_event = SDL_RegisterEvents(1);
    if(gui->wakeup_event == 0) {
        gui_perror("SDL_RegisterEvents()");
        m_string_printf(error, "Can't register events: %s", SDL_GetError());
        SDL_Quit();
        return false;
    }
    plat_run_set_wakeup(gui_backend_wakeup, gui);
    return true;
}

void gui_backend_process_events(gui_t* gui, uint64_t* pump_ns, uint32_t* count) {
    // Pumped once, which also runs the tray's GTK loop, then only taken from the queue
    const uint64_t start = SDL_GetTicksNS();
    SDL_PumpEvents();
    *pump_ns = SDL_GetTicksNS() - start;
    *count = 0;
    SDL_Event event;
    while(SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) > 0) {
        (*count)++;
        if(event.type == gui->wakeup_event) {
            // Only needed to stop waiting for events
            continue;
        }

        if(event.type == SDL_EVENT_QUIT) {
            // QUIT sent when terminating the process and when exiting from tray menu, exit immediately
            PLAT_LOG_D(PFX, "Quit requested");
            gui->should_close = true;
            return;
        }

        if(event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
           event.window.windowID == SDL_GetWindowID(gui->window)) {
            // Window was closed, respect background mode settings
            if(gui->app->settings->background_on_close && gui->tray != NULL) {
                PLAT_LOG_D(PFX, "Window closed, moving to background");
                gui_window_hide(gui);
            } else {
                PLAT_LOG_D(PFX, "Window closed, quitting");
                gui->should_close = true;
            }
            return;
        }

        if((event.type == SDL_EVENT_WINDOW_HIDDEN || event.type == SDL_EVENT_WINDOW_SHOWN) &&
           event.window.windowID == SDL_GetWindowID(gui->window)) {
            gui->background_mode = event.type == SDL_EVENT_WINDOW_HIDDEN;
            if(!gui->background_mode) {
                gui->bg_state.refresh_time = 0;
                gui->bg_state.notifs_time = 0;
            }
            PLAT_LOG_T(PFX, "Window %s", gui->background_mode ? "hidden" : "shown");
            gui_tray_update(gui);
            return;
        }

        gui_window_process_event(gui, &event);
    }
}

void gui_backend_wait_idle_time(gui_t* gui) {
    UNUSED(gui);

    SDL_WaitEventTimeout(NULL, 10);
}

void gui_backend_free(gui_t* gui) {
    UNUSED(gui);

    // Other threads can still be running and queue more
    plat_run_set_wakeup(NULL, NULL);
    SDL_Quit();
}
