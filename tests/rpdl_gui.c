#define TEST_SUITE "rpdl_gui"
#include "gui_env.h"
#include "http_server.h"

static void rpdl_env_draw(gui_env_t* env) {
    gui_ui_rpdl(&env->gui);
    gui_ui_popups(&env->gui);
}

static int32_t rpdl_handler(void* ctx, const char* path, m_string_ptr body) {
    UNUSED(ctx);
    if(strncmp(path, "/api/torrents?", 14) != 0) return 404;
    m_string_set_cstr(
        body,
        "{\"data\":{\"results\":[{\"torrent_id\":7,\"title\":\"Game\",\"file_size\":2048,"
        "\"seeders\":3,\"leechers\":1,\"upload_date\":1700000000},{\"torrent_id\":8,\"title\":"
        "\"Game Old\",\"file_size\":1024,\"seeders\":\"0\",\"leechers\":0,\"upload_date\":"
        "1600000000}]}}");
    return 200;
}

// Hovering everything finds no conflicting ids
static void rpdl_hover_all(gui_env_t* env) {
    for(float32_t y = 0.0f; y < env->gui.io->DisplaySize.y; y += 8.0f) {
        for(float32_t x = 0.0f; x < env->gui.io->DisplaySize.x; x += 32.0f) {
            ImGuiIO_AddMousePosEvent(env->gui.io, x, y);
            gui_env_frame(env);
        }
    }
}

TEST(search) {
    gui_env_t env;
    gui_env_init(&env, rpdl_env_draw);
    http_server_t http;
    http_server_init(&http, rpdl_handler, NULL);
    m_string_t host;
    m_string_init_printf(host, "http://127.0.0.1:%d", http.port);
    env.app->rpdl_host = m_string_get_cstr(host);
    game_t* game = app_game_create(env.app, 42);
    m_string_set_cstr(game->name, "Tom & Jerry");

    gui_ui_rpdl_search_open(&env.gui, game);
    bool searched = false;
    for(int32_t i = 0; i < 2000 && !searched; i++) {
        plat_run_tick();
        gui_env_frame(&env);
        searched = app_rpdl_search_state(env.app) == APP_RPDL_SEARCH_DONE;
    }
    gui_env_frames(&env, 4);
    const bool opened = gui_ui_popup_is_open(&env.gui, "rpdl_search");
    plat_mutex_acquire(http.mutex, PLAT_TIMEOUT_FOREVER);
    const bool query = strstr(m_string_get_cstr(http.requests), "search=TomAndJerry&") != NULL;
    plat_mutex_release(http.mutex);
    rpdl_hover_all(&env);

    // Closes when the game is gone
    app_game_delete(env.app, game);
    gui_env_frames(&env, 4);
    const bool closed = !gui_ui_popup_is_open(&env.gui, "rpdl_search");

    gui_env_free(&env);
    http_server_free(&http);
    m_string_clear(host);
    CHECK(searched);
    CHECK(opened);
    CHECK(query);
    CHECK(closed);
}

// Shown while a login is needed, closing it gives up on the login
TEST(account) {
    gui_env_t env;
    gui_env_init(&env, rpdl_env_draw);
    // Never the real RPDL, nothing is sent without credentials anyway
    env.app->rpdl_host = "http://127.0.0.1:1";
    app_rpdl_torrent(env.app, 7, false);
    gui_ui_tick(&env.gui);
    gui_env_frames(&env, 4);
    const bool opened = gui_ui_popup_is_open(&env.gui, "rpdl_account");
    rpdl_hover_all(&env);
    gui_env_key(&env, ImGuiKey_Escape);
    gui_ui_tick(&env.gui);
    gui_env_frames(&env, 2);
    const bool closed = !gui_ui_popup_is_open(&env.gui, "rpdl_account");
    const bool cancelled = app_rpdl_login_prompt(env.app) == 0;
    gui_env_free(&env);
    CHECK(opened);
    CHECK(closed);
    CHECK(cancelled);
}
