#define TEST_SUITE "f95zone_gui"
#include "gui_env.h"

static void f95zone_env_draw(gui_env_t* env) {
    gui_ui_f95zone(&env->gui);
    gui_ui_popups(&env->gui);
}

// Shown after each successful check like Python, replacing the last one and closed when none
TEST(notifications) {
    gui_env_t env;
    gui_env_init(&env, f95zone_env_draw);
    gui_env_frames(&env, 2);
    const bool none_at_start = !gui_ui_popup_is_open(&env.gui, "notifications");

    env.app->refresh.notifs_alerts = 2;
    env.app->refresh.notifs_inbox = 0;
    env.app->refresh.notifs_generation++;
    gui_env_frames(&env, 4);
    const bool opened = gui_ui_popup_is_open(&env.gui, "notifications");

    env.app->refresh.notifs_alerts = 0;
    env.app->refresh.notifs_generation++;
    gui_env_frames(&env, 4);
    const bool closed = !gui_ui_popup_is_open(&env.gui, "notifications");

    gui_env_free(&env);
    CHECK(none_at_start);
    CHECK(opened);
    CHECK(closed);
}

TEST(search) {
    gui_env_t env;
    gui_env_init(&env, f95zone_env_draw);
    // Never the real F95zone
    env.app->f95zone_host = "http://127.0.0.1:1";
    gui_ui_search_open(&env.gui, "game");
    gui_env_frames(&env, 4);
    const bool opened = gui_ui_popup_is_open(&env.gui, "search");
    // Hovering everything finds no conflicting ids
    for(float32_t y = 0.0f; y < env.gui.io->DisplaySize.y; y += 24.0f) {
        ImGuiIO_AddMousePosEvent(env.gui.io, env.gui.io->DisplaySize.x / 2.0f, y);
        gui_env_frame(&env);
    }
    gui_env_free(&env);
    CHECK(opened);
}
