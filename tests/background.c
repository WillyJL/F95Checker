#define TEST_SUITE "background"
#include "gui_env.h"

#include "gui/background.h"

TEST(timer) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    gui_t* gui = &env.gui;
    app_t* app = env.app;
    app->settings->bg_refresh_interval = 30;

    // Only in background mode
    gui_background_tick(gui, 1000);
    const timestamp_t shown = gui->bg_state.refresh_time;

    gui->background_mode = true;
    gui_background_tick(gui, 1000);
    const timestamp_t scheduled = gui->bg_state.refresh_time;
    gui_background_tick(gui, 1000 + 30 * 60);
    const uint32_t before = app->refresh.results_generation;
    // Nothing to check, so it's done right away
    gui_background_tick(gui, 1001 + 30 * 60);
    const uint32_t after = app->refresh.results_generation;
    const timestamp_t ran = gui->bg_state.refresh_time;
    gui_background_tick(gui, 2000 + 30 * 60);
    const timestamp_t rescheduled = gui->bg_state.refresh_time;

    // Not while a refresh is running
    gui->bg_state.refresh_time = 0;
    app->refresh.active = true;
    gui_background_tick(gui, 5000);
    const timestamp_t refreshing = gui->bg_state.refresh_time;
    app->refresh.active = false;

    gui_background_set_paused(gui, true);
    gui_background_tick(gui, 5000);
    const timestamp_t paused = gui->bg_state.refresh_time;
    gui_background_set_paused(gui, false);
    gui_background_tick(gui, 5000);
    const timestamp_t unpaused = gui->bg_state.refresh_time;

    gui_env_free(&env);
    CHECK_INT(shown, 0);
    CHECK_INT(scheduled, 1000 + 30 * 60);
    CHECK_INT(before, 0);
    CHECK_INT(after, 1);
    CHECK_INT(ran, 0);
    CHECK_INT(rescheduled, 2000 + 60 * 60);
    CHECK_INT(refreshing, 0);
    CHECK_INT(paused, 0);
    CHECK_INT(unpaused, 5000 + 30 * 60);
}

TEST(refresh_resets_timer) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    env.gui.bg_state.refresh_time = 1234;
    env.app->refresh.active = true;
    const bool busy = gui_refresh(&env.gui, NULL, 0, 0);
    const timestamp_t kept = env.gui.bg_state.refresh_time;
    env.app->refresh.active = false;
    const bool started = gui_refresh(&env.gui, NULL, 0, 0);
    const timestamp_t reset = env.gui.bg_state.refresh_time;

    gui_env_free(&env);
    CHECK(!busy);
    CHECK_INT(kept, 1234);
    CHECK(started);
    CHECK_INT(reset, 0);
}

// Python's separate timer for checking notifications, only when nothing else is due
TEST(notifs_timer) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    gui_t* gui = &env.gui;
    app_t* app = env.app;
    app->settings->bg_refresh_interval = 30;
    app->settings->bg_notifs_interval = 10;
    gui->background_mode = true;

    gui_background_tick(gui, 1000);
    const timestamp_t refresh_scheduled = gui->bg_state.refresh_time;
    const timestamp_t off = gui->bg_state.notifs_time;
    app->settings->check_notifs = true;
    gui_background_tick(gui, 1000);
    const timestamp_t scheduled = gui->bg_state.notifs_time;
    const timestamp_t next = gui_background_next(gui);
    // Fails without F95zone, but the timer starts over all the same
    app->f95zone_host = "http://127.0.0.1:1";
    gui_background_tick(gui, 1001 + 10 * 60);
    const bool checking = app->refresh.active && app->refresh.total == 1;
    const timestamp_t ran = gui->bg_state.notifs_time;
    const timestamp_t refresh_kept = gui->bg_state.refresh_time;
    app_refresh_cancel(app);
    for(int32_t i = 0; i < 2000 && app->refresh.active; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    // The background refresh leaves the notifications to their own timer
    gui->bg_state.notifs_time = 0;
    gui_background_tick(gui, 1001 + 30 * 60);
    const bool refresh_without_notifs = !app->refresh.active ||
                                        (app->refresh.total == 0 && !app->refresh.notifs);
    const timestamp_t still_off = gui->bg_state.notifs_time;

    gui_env_free(&env);
    CHECK_INT(refresh_scheduled, 1000 + 30 * 60);
    CHECK_INT(off, 0);
    CHECK_INT(scheduled, 1000 + 10 * 60);
    CHECK_INT(next, 1000 + 10 * 60);
    CHECK(checking);
    CHECK_INT(ran, 0);
    CHECK_INT(refresh_kept, 1000 + 30 * 60);
    CHECK(refresh_without_notifs);
    CHECK_INT(still_off, 0);
}

TEST(notifs_check_resets_timers) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    env.app->f95zone_host = "http://127.0.0.1:1";
    env.gui.bg_state.refresh_time = 1234;
    env.gui.bg_state.notifs_time = 5678;
    const bool started = gui_notifs_check(&env.gui);
    const timestamp_t refresh = env.gui.bg_state.refresh_time;
    const timestamp_t notifs = env.gui.bg_state.notifs_time;
    app_refresh_cancel(env.app);
    gui_env_free(&env);
    CHECK(started);
    CHECK_INT(refresh, 0);
    CHECK_INT(notifs, 0);
}
