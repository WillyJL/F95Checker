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
