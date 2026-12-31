#include "../_ui.h"
#include "gui/background.h"

void gui_ui_games_recheck(gui_t* gui, game_t* const* games, size_t count) {
    // Python refreshes the whole library when none are selected
    if(count == 0 || !gui_refresh(gui, games, count, APP_REFRESH_FULL | APP_REFRESH_NO_NOTIFS)) {
        return;
    }
    // Python also adds the event to custom games and while already refreshing, though they aren't
    // rechecked
    for(size_t i = 0; i < count; i++) {
        if(games[i]->custom) continue;
        app_game_add_timeline_event(gui->app, games[i], GAME_TIMELINE_EVENT_RECHECK_USER_REQ, NULL);
    }
}
