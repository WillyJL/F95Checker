#include "background.h"

#define PFX "Gui"

bool gui_refresh(gui_t* gui, game_t* const* games, size_t count, app_refresh_flags_t flags) {
    if(!app_refresh(gui->app, games, count, flags)) {
        return false;
    }
    gui->bg_state.refresh_time = 0;
    gui->ui_state.refresh_ratio_smooth = 0.0f;
    gui->ui_state.refresh_bar_shown = true;
    return true;
}

void gui_background_set_paused(gui_t* gui, bool paused) {
    PLAT_LOG_D(PFX, "Background refresh %s", paused ? "paused" : "unpaused");
    gui->bg_state.paused = paused;
    gui->bg_state.refresh_time = 0;
}

void gui_background_tick(gui_t* gui, timestamp_t now) {
    if(!gui->background_mode || gui->bg_state.paused || gui->app->refresh.active) {
        return;
    }
    // TODO: notifications check timer, once notifications are ported
    if(gui->bg_state.refresh_time == 0) {
        gui->bg_state.refresh_time = now + gui->app->settings->bg_refresh_interval * 60;
        PLAT_LOG_D(
            PFX,
            "Next background refresh in %d minutes",
            gui->app->settings->bg_refresh_interval);
    } else if(now > gui->bg_state.refresh_time) {
        PLAT_LOG_D(PFX, "Running background refresh");
        gui_refresh(gui, NULL, 0, 0);
    }
}
