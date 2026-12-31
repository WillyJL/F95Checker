#include "tray.h"

#include "background.h"
#include "window.h"

#include <plat/_plat_app.h>

#define PFX "Gui"

#define TRAY_NEXT_REFRESH_INDEX 1
#define TRAY_TOGGLE_PAUSE_INDEX 3
#define TRAY_ANIMATION_FPS      8

static void gui_tray_callback_watermark(void* ctx, SDL_TrayEntry* invoker) {
    PLAT_LOG_T(PFX, "Tray watermark clicked");
    gui_t* gui = ctx;
    UNUSED(invoker);

    gui_window_show(gui);
}

static void gui_tray_callback_refresh_now(void* ctx, SDL_TrayEntry* invoker) {
    PLAT_LOG_T(PFX, "Tray refresh now clicked");
    gui_t* gui = ctx;
    UNUSED(invoker);

    if(gui->app->refresh.active) {
        app_refresh_cancel(gui->app);
    } else {
        gui_refresh(gui, NULL, 0, 0);
    }
    gui_tray_update(gui);
}

static void gui_tray_callback_toggle_pause(void* ctx, SDL_TrayEntry* invoker) {
    PLAT_LOG_T(PFX, "Tray toggle pause clicked");
    gui_t* gui = ctx;
    UNUSED(invoker);

    gui_background_set_paused(gui, !gui->bg_state.paused);
    gui_tray_update(gui);
}

static void gui_tray_callback_toggle_gui(void* ctx, SDL_TrayEntry* invoker) {
    PLAT_LOG_T(PFX, "Tray toggle GUI clicked");
    gui_t* gui = ctx;
    UNUSED(invoker);

    if(gui->background_mode) {
        gui_window_show(gui);
    } else {
        gui_window_hide(gui);
    }
}

static void gui_tray_callback_quit(void* ctx, SDL_TrayEntry* invoker) {
    PLAT_LOG_T(PFX, "Tray quit clicked");
    gui_t* gui = ctx;
    UNUSED(gui);
    UNUSED(invoker);

    SDL_Event event;
    event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&event);
}

static const char* gui_tray_refresh_now_label(gui_t* gui) {
    return gui->app->refresh.active ? "Cancel Refresh" : "Refresh Now!";
}

static const char* gui_tray_toggle_pause_label(gui_t* gui) {
    return gui->bg_state.paused ? "Unpause Auto Refresh" : "Pause Auto Refresh";
}

// Entries only shown in background mode
static void gui_tray_add_background_entries(gui_t* gui) {
    gui->tray_items.next_refresh = SDL_InsertTrayEntryAt(
        gui->tray_menu,
        TRAY_NEXT_REFRESH_INDEX,
        m_string_get_cstr(gui->tray_state.next_refresh_str),
        SDL_TRAYENTRY_BUTTON | SDL_TRAYENTRY_DISABLED);
    gui->tray_items.toggle_pause = SDL_InsertTrayEntryAt(
        gui->tray_menu,
        TRAY_TOGGLE_PAUSE_INDEX,
        gui_tray_toggle_pause_label(gui),
        SDL_TRAYENTRY_BUTTON);
    SDL_SetTrayEntryCallback(gui->tray_items.toggle_pause, gui_tray_callback_toggle_pause, gui);
}

bool gui_tray_init(gui_t* gui) {
    m_string_init_set(gui->tray_state.next_refresh_str, "Next Refresh: N/A");
    gui->tray = SDL_CreateTray(gui->icons.logo, PLAT_APP_NAME " WIP C Rewrite");
    if(gui->tray == NULL) {
        PLAT_LOG_W(PFX, "SDL_CreateTray(): %s, running without a tray", SDL_GetError());
        return false;
    }
    PLAT_LOG_D(PFX, "Created tray");

    gui->tray_menu = SDL_CreateTrayMenu(gui->tray);

    gui->tray_items.watermark = SDL_InsertTrayEntryAt(
        gui->tray_menu,
        -1,
        PLAT_APP_NAME " " PLAT_APP_VERSION,
        SDL_TRAYENTRY_BUTTON);
    SDL_SetTrayEntryCallback(gui->tray_items.watermark, gui_tray_callback_watermark, gui);

    gui->tray_items.refresh_now = SDL_InsertTrayEntryAt(
        gui->tray_menu,
        -1,
        gui_tray_refresh_now_label(gui),
        SDL_TRAYENTRY_BUTTON);
    SDL_SetTrayEntryCallback(gui->tray_items.refresh_now, gui_tray_callback_refresh_now, gui);

    gui->tray_items.toggle_gui = SDL_InsertTrayEntryAt(
        gui->tray_menu,
        -1,
        gui->background_mode ? "Switch to GUI" : "Switch to BG",
        SDL_TRAYENTRY_BUTTON);
    SDL_SetTrayEntryCallback(gui->tray_items.toggle_gui, gui_tray_callback_toggle_gui, gui);

    gui->tray_items.quit = SDL_InsertTrayEntryAt(gui->tray_menu, -1, "Quit", SDL_TRAYENTRY_BUTTON);
    SDL_SetTrayEntryCallback(gui->tray_items.quit, gui_tray_callback_quit, gui);

    gui->tray_items.next_refresh = NULL;
    gui->tray_items.toggle_pause = NULL;
    if(gui->background_mode) {
        gui_tray_add_background_entries(gui);
    }
    gui->tray_state.prev_bg = gui->background_mode;
    gui->tray_state.prev_paused = gui->bg_state.paused;
    gui->tray_state.prev_refreshing = gui->app->refresh.active;
    gui->tray_state.prev_refresh_time = -1;
    gui->tray_state.prev_frame = -1;
    gui_tray_update(gui);

    return true;
}

// The time of day like Python, so it doesn't go stale while the menu is open
static void gui_tray_update_next_refresh(gui_t* gui) {
    const timestamp_t next = gui_background_next(gui);
    if(gui->tray_state.prev_refresh_time == next) {
        return;
    }
    gui->tray_state.prev_refresh_time = next;

    m_string_set_cstr(gui->tray_state.next_refresh_str, "Next Refresh: ");
    if(gui->bg_state.paused) {
        m_string_cat_cstr(gui->tray_state.next_refresh_str, "Paused");
    } else if(next != 0) {
        const time_t refresh_time = next;
        struct tm date = *localtime(&refresh_time);
        char time_str[16];
        strftime(time_str, sizeof(time_str), "%H:%M", &date);
        m_string_cat_cstr(gui->tray_state.next_refresh_str, time_str);
    } else if(gui->app->refresh.active) {
        m_string_cat_cstr(gui->tray_state.next_refresh_str, "Now");
    } else {
        m_string_cat_cstr(gui->tray_state.next_refresh_str, "N/A");
    }
    if(gui->tray_items.next_refresh != NULL) {
        SDL_SetTrayEntryLabel(
            gui->tray_items.next_refresh,
            m_string_get_cstr(gui->tray_state.next_refresh_str));
    }
}

// Cheap when nothing changed, called every tick
void gui_tray_update(gui_t* gui) {
    if(gui->tray == NULL) {
        return;
    }
    const bool refreshing = gui->app->refresh.active;
    const bool paused = gui->bg_state.paused;
    bool next_refresh_changed = false;

    if(gui->tray_state.prev_bg != gui->background_mode) {
        gui->tray_state.prev_bg = gui->background_mode;
        SDL_SetTrayEntryLabel(
            gui->tray_items.toggle_gui,
            gui->background_mode ? "Switch to GUI" : "Switch to BG");
        if(gui->background_mode) {
            gui_tray_add_background_entries(gui);
        } else {
            SDL_RemoveTrayEntry(gui->tray_items.next_refresh);
            gui->tray_items.next_refresh = NULL;
            SDL_RemoveTrayEntry(gui->tray_items.toggle_pause);
            gui->tray_items.toggle_pause = NULL;
        }
        // Icon is only shown paused in background mode
        gui->tray_state.prev_frame = -2;
    }

    if(gui->tray_state.prev_paused != paused) {
        gui->tray_state.prev_paused = paused;
        if(gui->tray_items.toggle_pause != NULL) {
            SDL_SetTrayEntryLabel(gui->tray_items.toggle_pause, gui_tray_toggle_pause_label(gui));
        }
        next_refresh_changed = true;
        gui->tray_state.prev_frame = -2;
    }

    if(gui->tray_state.prev_refreshing != refreshing) {
        gui->tray_state.prev_refreshing = refreshing;
        SDL_SetTrayEntryLabel(gui->tray_items.refresh_now, gui_tray_refresh_now_label(gui));
        next_refresh_changed = true;
    }

    if(next_refresh_changed) {
        gui->tray_state.prev_refresh_time = -1;
    }
    gui_tray_update_next_refresh(gui);

    // -1 is the idle or paused icon
    const int32_t frame = refreshing ? (int32_t)(plat_time_get_mono_ms() * TRAY_ANIMATION_FPS /
                                                 1000 % ARRAY_LEN(gui->icons.refreshing)) :
                                       -1;
    if(gui->tray_state.prev_frame != frame) {
        gui->tray_state.prev_frame = frame;
        SDL_SetTrayIcon(
            gui->tray,
            frame >= 0                       ? gui->icons.refreshing[frame] :
            (gui->background_mode && paused) ? gui->icons.paused :
                                               gui->icons.logo);
    }
}

void gui_tray_free(gui_t* gui) {
    // Menu and entries tied to the tray are destroyed automatically
    if(gui->tray != NULL) {
        SDL_DestroyTray(gui->tray);
    }

    m_string_clear(gui->tray_state.next_refresh_str);
}
