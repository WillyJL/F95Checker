#define TEST_SUITE "f95zone_gui"
#include "gui_env.h"
#include "http_server.h"

#include "app/_app.h"

#include <dcimgui/dcimgui_internal.h>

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

static int32_t search_handler(void* ctx, const char* path, m_string_ptr body) {
    UNUSED(ctx);
    if(strncmp(path, "/sam/latest_alpha/latest_data.php?", 34) != 0) return 404;
    m_string_set_cstr(
        body,
        "{\"status\":\"ok\",\"msg\":{\"data\":[{\"title\":\"Found\",\"creator\":"
        "\"Dev\",\"thread_id\":42}]}}");
    return 200;
}

TEST(search_keeps_size) {
    gui_env_t env;
    gui_env_init(&env, f95zone_env_draw);
    http_server_t http;
    http_server_init(&http, search_handler, NULL);
    m_string_t host;
    m_string_init_printf(host, "http://127.0.0.1:%d", http.port);
    env.app->f95zone_host = m_string_get_cstr(host);
    app_f95zone_set_waits(env.app, 5000, 120000, 0);

    gui_ui_search_open(&env.gui, "game");
    bool found = false;
    for(int32_t i = 0; i < 2000 && !found; i++) {
        plat_run_tick();
        gui_env_frame(&env);
        found = app_search_state(env.app) == APP_SEARCH_DONE;
    }
    gui_env_frames(&env, 4);
    const ImGuiWindow* window = ImGui_GetCurrentContext()->OpenPopupStack.Data[0].Window;
    const ImVec2 size = window->Size;
    gui_env_frames(&env, 4);
    const ImVec2 later = window->Size;

    gui_env_free(&env);
    http_server_free(&http);
    m_string_clear(host);
    CHECK(found);
    CHECK_FLOAT(later.x, size.x);
    CHECK_FLOAT(later.y, size.y);
}

static int32_t ddl_handler(void* ctx, const char* path, m_string_ptr body) {
    UNUSED(ctx);
    if(strcmp(path, "/sam/dddl.php?raw=1") != 0) return 404;
    m_string_set_cstr(
        body,
        "{\"status\":\"ok\",\"msg\":{\"session\":\"s\",\"files\":{\"[SPOILER=Win]\":{"
        "\"Game\":{\"file_id\":\"f1\",\"filename\":\"game.zip\",\"size\":2048,\"date\":"
        "\"2024-03-05\",\"hash\":\"abc\"},\"Old\":\"old.zip\"},\"Mac\":{\"Game\":{"
        "\"file_id\":\"f2\",\"filename\":\"mac.zip\",\"size\":10,\"date\":\"2024-03-05\","
        "\"hash\":\"def\"}}}}}");
    return 200;
}

TEST(ddl) {
    gui_env_t env;
    gui_env_init(&env, f95zone_env_draw);
    http_server_t http;
    http_server_init(&http, ddl_handler, NULL);
    m_string_t host;
    m_string_init_printf(host, "http://127.0.0.1:%d", http.port);
    env.app->f95zone_host = m_string_get_cstr(host);
    app_f95zone_set_waits(env.app, 5000, 120000, 0);
    game_t* game = app_game_create(env.app, 42);
    m_string_set_cstr(game->name, "Game");

    gui_ui_ddl_open(&env.gui, game);
    bool listed = false;
    for(int32_t i = 0; i < 2000 && !listed; i++) {
        plat_run_tick();
        gui_env_frame(&env);
        listed = app_ddl_state(env.app) == APP_DDL_DONE;
    }
    gui_env_frames(&env, 4);
    const bool opened = gui_ui_popup_is_open(&env.gui, "ddl");
    // Hovering everything finds no conflicting ids
    for(float32_t y = 0.0f; y < env.gui.io->DisplaySize.y; y += 8.0f) {
        for(float32_t x = 0.0f; x < env.gui.io->DisplaySize.x; x += 32.0f) {
            ImGuiIO_AddMousePosEvent(env.gui.io, x, y);
            gui_env_frame(&env);
        }
    }

    // Closes when the game is gone
    app_game_delete(env.app, game);
    gui_env_frames(&env, 4);
    const bool closed = !gui_ui_popup_is_open(&env.gui, "ddl");

    gui_env_free(&env);
    http_server_free(&http);
    m_string_clear(host);
    CHECK(listed);
    CHECK(opened);
    CHECK(closed);
}
