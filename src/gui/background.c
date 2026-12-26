#include "background.h"

#define PFX "Gui"

// Like Python's start_refresh_task(), which resets the background timers unless they run it
static void gui_refresh_started(gui_t* gui, bool reset_timers) {
    if(reset_timers) {
        gui->bg_state.refresh_time = 0;
        gui->bg_state.notifs_time = 0;
    }
    gui->ui_state.refresh_ratio_smooth = 0.0f;
    gui->ui_state.refresh_bar_shown = true;
}

bool gui_refresh(gui_t* gui, game_t* const* games, size_t count, app_refresh_flags_t flags) {
    if(!app_refresh(gui->app, games, count, flags)) {
        return false;
    }
    gui_refresh_started(gui, true);
    return true;
}

bool gui_notifs_check(gui_t* gui) {
    if(!app_notifs_check(gui->app)) {
        return false;
    }
    gui_refresh_started(gui, true);
    return true;
}

bool gui_import_f95zone(gui_t* gui, bool bookmarks) {
    if(!app_import_f95zone(gui->app, bookmarks)) {
        return false;
    }
    gui_refresh_started(gui, false);
    return true;
}

timestamp_t gui_background_next(gui_t* gui) {
    const timestamp_t refresh = gui->bg_state.refresh_time;
    const timestamp_t notifs = gui->bg_state.notifs_time;
    // Python falls back to the intervals, which are minutes and not times
    if(refresh == 0 || notifs == 0) return MAX(refresh, notifs);
    return MIN(refresh, notifs);
}

void gui_background_set_paused(gui_t* gui, bool paused) {
    PLAT_LOG_D(PFX, "Background refresh %s", paused ? "paused" : "unpaused");
    gui->bg_state.paused = paused;
    gui->bg_state.refresh_time = 0;
    gui->bg_state.notifs_time = 0;
}

void gui_background_tick(gui_t* gui, timestamp_t now) {
    if(!gui->background_mode || gui->bg_state.paused || gui->app->refresh.active) {
        return;
    }
    if(gui->bg_state.refresh_time == 0) {
        gui->bg_state.refresh_time = now + gui->app->settings->bg_refresh_interval * 60;
        PLAT_LOG_D(
            PFX,
            "Next background refresh in %d minutes",
            gui->app->settings->bg_refresh_interval);
    } else if(now > gui->bg_state.refresh_time) {
        PLAT_LOG_D(PFX, "Running background refresh");
        gui->bg_state.refresh_time = 0;
        if(app_refresh(gui->app, NULL, 0, APP_REFRESH_NO_NOTIFS)) gui_refresh_started(gui, false);
    } else if(gui->app->settings->check_notifs) {
        if(gui->bg_state.notifs_time == 0) {
            gui->bg_state.notifs_time = now + gui->app->settings->bg_notifs_interval * 60;
            PLAT_LOG_D(
                PFX,
                "Next background notifications check in %d minutes",
                gui->app->settings->bg_notifs_interval);
        } else if(now > gui->bg_state.notifs_time) {
            PLAT_LOG_D(PFX, "Running background notifications check");
            gui->bg_state.notifs_time = 0;
            if(app_notifs_check(gui->app)) gui_refresh_started(gui, false);
        }
    }
}
