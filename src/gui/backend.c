#include "backend.h"

#include "tray.h"
#include "window.h"

#define PFX "Gui"

bool gui_backend_init(gui_t* gui) {
    UNUSED(gui);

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
                return false;
            }
        } else {
            return false;
        }
    }

    PLAT_LOG_D(
        PFX,
        "SDL %d initialized, video driver '%s'",
        SDL_GetVersion(),
        SDL_GetCurrentVideoDriver());
    return true;
}

void gui_backend_process_events(gui_t* gui) {
    SDL_Event event;
    while(SDL_PollEvent(&event)) {
        if(event.type == SDL_EVENT_QUIT) {
            // QUIT sent when terminating the process and when exiting from tray menu, exit immediately
            PLAT_LOG_D(PFX, "Quit requested");
            gui->should_close = true;
            return;
        }

        if(event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
           event.window.windowID == SDL_GetWindowID(gui->window)) {
            // Window was closed, respect background mode settings
            if(gui->app->settings->background_on_close) {
                PLAT_LOG_D(PFX, "Window closed, moving to background");
                SDL_HideWindow(gui->window);
            } else {
                PLAT_LOG_D(PFX, "Window closed, quitting");
                gui->should_close = true;
            }
            return;
        }

        if((event.type == SDL_EVENT_WINDOW_HIDDEN || event.type == SDL_EVENT_WINDOW_SHOWN) &&
           event.window.windowID == SDL_GetWindowID(gui->window)) {
            gui->background_mode = event.type == SDL_EVENT_WINDOW_HIDDEN;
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

    SDL_Quit();
}
