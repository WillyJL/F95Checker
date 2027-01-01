#define TEST_SUITE "window"
#include "test.h"

#include "gui/backend.h"
#include "gui/fonts.h"
#include "gui/ini.h"
#include "gui/window.h"

#include <dcimgui/backends/dcimgui_impl_sdl3.h>
#include <dcimgui/dcimgui_internal.h>
#include <plat/_plat_app.h>

// ImGui without a window or renderer
typedef struct {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
} window_env_t;

static void window_env_context_init(window_env_t* env) {
    ImGui_CreateContext(NULL);
    env->gui.io = ImGui_GetIO();
    env->gui.style = ImGui_GetStyle();
    env->gui.io->IniFilename = NULL;
    env->gui.io->DisplaySize = (ImVec2){1280.0f, 720.0f};
    env->gui.io->DeltaTime = 1.0f / 60.0f;
    env->gui.io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    gui_fonts_init(&env->gui);
}

static void window_env_context_free(window_env_t* env) {
    // There is no renderer that could still be using them
    ImVector_ImTextureDataPtr* textures = &ImGui_GetPlatformIO()->Textures;
    for(int32_t i = 0; i < textures->Size; i++) {
        ImTextureData_SetStatus(textures->Data[i], ImTextureStatus_Destroyed);
    }
    gui_fonts_free(&env->gui);
    ImGui_DestroyContext(NULL);
}

static void window_env_init(window_env_t* env) {
    env->dir = test_temp_dir_init();
    env->app = app_init(env->dir, NULL);
    env->app->open_util = "true";
    // Never the real integrated browser
    env->app->webview_exe = "true";
    // Never the real port, a real instance may be running
    env->app->rpc_port = 0;
    // Never real desktop notifications
    env->app->notify_bus = "";
    env->gui = (gui_t){.app = env->app};
    window_env_context_init(env);
}

static void window_env_free(window_env_t* env) {
    window_env_context_free(env);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

// Returns the size of the main window
static ImVec2 window_env_frame(window_env_t* env, const ImVec2* set_size) {
    UNUSED(env);
    ImGui_NewFrame();
    if(set_size != NULL) {
        ImGui_SetNextWindowSize(*set_size, ImGuiCond_Always);
    }
    ImGui_Begin(PLAT_APP_NAME, NULL, ImGuiWindowFlags_None);
    const ImVec2 size = ImGui_GetWindowSize();
    ImGui_End();
    ImGui_EndFrame();
    return size;
}

TEST(ini_get_point) {
    // Saved by Python
    m_string_t ini;
    m_string_init_set(
        ini,
        "[Window][Debug##Default]\nPos=60,60\nSize=400,400\n\n"
        "[Window][F95Checker]\nScreenPos=-1900,45\nPos=0,0\nSize=1500,900\nCollapsed=0\n\n"
        "[Table][0x12345678,22]\nSize=1,2\nOther=3,4\n\n");
    SDL_Point point;
    CHECK(gui_ini_get_point(ini, "Size", &point));
    CHECK_INT(point.x, 1500);
    CHECK_INT(point.y, 900);
    CHECK(gui_ini_get_point(ini, "ScreenPos", &point));
    CHECK_INT(point.x, -1900);
    CHECK_INT(point.y, 45);
    CHECK(!gui_ini_get_point(ini, "Other", &point));
    CHECK(!gui_ini_get_point(ini, "Collapsed", &point));

    m_string_set(ini, "[Window][F95Checker]\nSize=1500\nScreenPos=");
    CHECK(!gui_ini_get_point(ini, "Size", &point));
    CHECK(!gui_ini_get_point(ini, "ScreenPos", &point));
    m_string_set(ini, "[Window][Other]\nSize=1,2\n");
    CHECK(!gui_ini_get_point(ini, "Size", &point));
    m_string_reset(ini);
    CHECK(!gui_ini_get_point(ini, "Size", &point));
    CHECK_INT(point.x, -1900);
    m_string_clear(ini);
}

TEST(ini_add_point) {
    m_string_t ini;
    m_string_init_set(ini, "[Window][A]\nSize=1,2\n\n[Window][F95Checker]\nSize=3,4\n\n");
    gui_ini_add_point(ini, "ScreenPos", (SDL_Point){-5, 6});
    CHECK_MSTR(ini, "[Window][A]\nSize=1,2\n\n[Window][F95Checker]\nScreenPos=-5,6\nSize=3,4\n\n");
    // Replaced in place, others with the same name elsewhere are left alone
    gui_ini_add_point(ini, "Size", (SDL_Point){7, 8});
    CHECK_MSTR(ini, "[Window][A]\nSize=1,2\n\n[Window][F95Checker]\nScreenPos=-5,6\nSize=7,8\n\n");
    gui_ini_add_int(ini, "Maximized", 1);
    int32_t maximized = 0;
    CHECK(gui_ini_get_int(ini, "Maximized", &maximized));
    CHECK_INT(maximized, 1);
    gui_ini_add_int(ini, "Maximized", 0);
    CHECK(gui_ini_get_int(ini, "Maximized", &maximized));
    CHECK_INT(maximized, 0);
    CHECK_MSTR(
        ini,
        "[Window][A]\nSize=1,2\n\n[Window][F95Checker]\nMaximized=0\nScreenPos=-5,6\nSize=7,8\n\n");
    m_string_set(ini, "[Window][A]\nSize=1,2\n");
    gui_ini_add_point(ini, "ScreenPos", (SDL_Point){-5, 6});
    CHECK_MSTR(ini, "[Window][A]\nSize=1,2\n");
    CHECK(!gui_ini_get_int(ini, "Maximized", &maximized));
    m_string_clear(ini);
}

TEST(ini_round_trip) {
    window_env_t env;
    window_env_init(&env);
    m_string_t ini;
    m_string_init(ini);
    gui_ini_read(&env.gui, ini);
    CHECK_MSTR(ini, "");

    const ImVec2 size = {900.0f, 500.0f};
    window_env_frame(&env, &size);
    env.gui.window_state.screen_pos = (SDL_Point){70, 80};
    env.gui.window_state.windowed_size = (SDL_Point){900, 500};
    gui_ini_save(&env.gui);

    // Saving again without drawing, like when staying in background, has to keep everything
    for(int32_t i = 0; i < 2; i++) {
        window_env_context_free(&env);
        window_env_context_init(&env);
        gui_ini_read(&env.gui, ini);
        SDL_Point point;
        CHECK(gui_ini_get_point(ini, "Size", &point));
        CHECK_INT(point.x, 900);
        CHECK_INT(point.y, 500);
        CHECK(gui_ini_get_point(ini, "ScreenPos", &point));
        CHECK_INT(point.x, 70);
        CHECK_INT(point.y, 80);
        ImGui_LoadIniSettingsFromMemory(m_string_get_cstr(ini), m_string_size(ini));
        gui_ini_save(&env.gui);
    }
    const ImVec2 loaded = window_env_frame(&env, NULL);
    CHECK_FLOAT(loaded.x, size.x);
    CHECK_FLOAT(loaded.y, size.y);
    m_string_clear(ini);
    window_env_free(&env);
}

// Opens like before maximizing, as maximized, instead of with a window the size of the screen
TEST(maximized_round_trip) {
    window_env_t env;
    window_env_init(&env);
    const SDL_WindowFlags maximized = SDL_WINDOW_MAXIMIZED;
    gui_window_track(
        &env.gui,
        &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_MOVED, .data1 = 70, .data2 = 80},
        0);
    gui_window_track(
        &env.gui,
        &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_RESIZED, .data1 = 900, .data2 = 500},
        0);
    // Resized before the maximized event is handled, as the flags are already set by then
    gui_window_track(
        &env.gui,
        &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_RESIZED, .data1 = 1920, .data2 = 1080},
        maximized);
    gui_window_track(
        &env.gui,
        &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_MOVED, .data1 = 0, .data2 = 0},
        maximized);
    gui_window_track(&env.gui, &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_MAXIMIZED}, maximized);
    // Also while fullscreen
    gui_window_track(
        &env.gui,
        &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_RESIZED, .data1 = 2560, .data2 = 1440},
        SDL_WINDOW_FULLSCREEN);
    // Stays maximized through minimizing
    gui_window_track(
        &env.gui,
        &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_MINIMIZED},
        SDL_WINDOW_MINIMIZED);
    const SDL_Point size = env.gui.window_state.windowed_size;
    const SDL_Point pos = env.gui.window_state.screen_pos;
    const bool was_maximized = env.gui.window_state.maximized;

    const ImVec2 screen = {1920.0f, 1080.0f};
    window_env_frame(&env, &screen);
    gui_ini_save(&env.gui);
    m_string_t ini;
    m_string_init(ini);
    gui_ini_read(&env.gui, ini);
    SDL_Point saved_size = {};
    SDL_Point saved_pos = {};
    int32_t saved_maximized = 0;
    const bool has_size = gui_ini_get_point(ini, "Size", &saved_size);
    const bool has_pos = gui_ini_get_point(ini, "ScreenPos", &saved_pos);
    const bool has_maximized = gui_ini_get_int(ini, "Maximized", &saved_maximized);

    // Restoring it is no longer maximized
    gui_window_track(&env.gui, &(SDL_WindowEvent){.type = SDL_EVENT_WINDOW_RESTORED}, 0);
    const bool restored = !env.gui.window_state.maximized;

    m_string_clear(ini);
    window_env_free(&env);
    CHECK_INT(size.x, 900);
    CHECK_INT(size.y, 500);
    CHECK_INT(pos.x, 70);
    CHECK_INT(pos.y, 80);
    CHECK(was_maximized);
    CHECK(has_size);
    CHECK_INT(saved_size.x, 900);
    CHECK_INT(saved_size.y, 500);
    CHECK(has_pos);
    CHECK_INT(saved_pos.x, 70);
    CHECK(has_maximized);
    CHECK_INT(saved_maximized, 1);
    CHECK(restored);
}

TEST(reachable) {
    const SDL_Rect displays[] = {{0, 30, 1920, 1050}, {1920, 0, 1280, 1024}};
#define REACHABLE(x, y) \
    gui_window_is_reachable((SDL_Rect){x, y, 800, 600}, displays, ARRAY_LEN(displays))
    CHECK(REACHABLE(100, 100));
    CHECK(REACHABLE(-799, 100));
    CHECK(!REACHABLE(-800, 100));
    CHECK(REACHABLE(3199, 100));
    CHECK(!REACHABLE(3200, 100));
    // Title bar would be above the usable area
    CHECK(REACHABLE(100, 31));
    CHECK(!REACHABLE(100, 30));
    CHECK(REACHABLE(100, 1080));
    CHECK(!REACHABLE(100, 1081));
    // Second display is shorter
    CHECK(!REACHABLE(2000, 1025));
#undef REACHABLE
    CHECK(gui_window_is_reachable((SDL_Rect){0, 0, 800, 600}, NULL, 0));
}

TEST(frame_ns) {
    CHECK_INT(gui_window_frame_ns(60.0f), 16666666);
    CHECK_INT(gui_window_frame_ns(144.0f), 6944444);
    // Unknown, and too slow to be real
    CHECK_INT(gui_window_frame_ns(0.0f), 16666666);
    CHECK_INT(gui_window_frame_ns(-1.0f), 16666666);
    CHECK_INT(gui_window_frame_ns(1.0f), 41666666);
}

// Only the tray could show it again, so it's never hidden without one
TEST(hide_needs_tray) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if(!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        PLAT_LOG_W("Test", "No video, skipping: %s", SDL_GetError());
        return;
    }
    window_env_t env;
    window_env_init(&env);
    env.gui.window = SDL_CreateWindow("test", 64, 64, 0);
    const bool created = env.gui.window != NULL;
    bool hidden_without = false;
    bool hidden_with = false;
    if(created) {
        gui_window_hide(&env.gui);
        hidden_without = SDL_GetWindowFlags(env.gui.window) & SDL_WINDOW_HIDDEN;
        // Only checked against NULL, never used by hiding
        env.gui.tray = (SDL_Tray*)1;
        gui_window_hide(&env.gui);
        hidden_with = SDL_GetWindowFlags(env.gui.window) & SDL_WINDOW_HIDDEN;
        env.gui.tray = NULL;
        SDL_DestroyWindow(env.gui.window);
    }
    window_env_free(&env);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    CHECK(created);
    CHECK(!hidden_without);
    CHECK(hidden_with);
}

// Draws a button and a drag value, centers are of the one to press
static int32_t window_drag_frame(window_env_t* env, int32_t* value, bool button, ImVec2* center) {
    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env->gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin(PLAT_APP_NAME, NULL, ImGuiWindowFlags_NoTitleBar);
    ImGui_SetCursorPos((ImVec2){1000.0f, 50.0f});
    ImGui_ButtonEx("###button", (ImVec2){200.0f, 20.0f});
    ImVec2 min = ImGui_GetItemRectMin();
    ImVec2 max = ImGui_GetItemRectMax();
    if(button) {
        *center = (ImVec2){(min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f};
    }
    ImGui_SetCursorPos((ImVec2){1000.0f, 100.0f});
    ImGui_SetNextItemWidth(200.0f);
    ImGui_DragIntEx("###value", value, 1.0f, 0, 0, "%d", ImGuiSliderFlags_None);
    min = ImGui_GetItemRectMin();
    max = ImGui_GetItemRectMax();
    if(!button) {
        *center = (ImVec2){(min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f};
    }
    ImGui_End();
    ImGui_EndFrame();
    gui_window_infinite_drag(&env->gui);
    return *value;
}

static void window_drag_event(window_env_t* env, SDL_Event event) {
    event.common.timestamp = SDL_GetTicksNS();
    gui_window_process_event(&env->gui, &event);
}

static void window_drag_motion(window_env_t* env, ImVec2 pos, ImVec2 rel) {
    window_drag_event(
        env,
        (SDL_Event){
            .motion = {
                .type = SDL_EVENT_MOUSE_MOTION,
                .windowID = SDL_GetWindowID(env->gui.window),
                .x = pos.x,
                .y = pos.y,
                .xrel = rel.x,
                .yrel = rel.y,
            }});
}

static void window_drag_button(window_env_t* env, bool down, ImVec2 pos) {
    window_drag_event(
        env,
        (SDL_Event){
            .button = {
                .type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP,
                .windowID = SDL_GetWindowID(env->gui.window),
                .button = SDL_BUTTON_LEFT,
                .down = down,
                .clicks = 1,
                .x = pos.x,
                .y = pos.y,
            }});
}

// Presses the button or the drag value and moves 10 px, returns whether it's an infinite drag
static bool window_drag_start(window_env_t* env, int32_t* value, bool button, ImVec2* center) {
    window_drag_frame(env, value, button, center);
    window_drag_motion(env, *center, (ImVec2){0.0f, 0.0f});
    window_drag_frame(env, value, button, center);
    window_drag_button(env, true, *center);
    window_drag_frame(env, value, button, center);
    const bool before_moving = env->gui.window_state.infinite_drag;
    const ImVec2 pos = {center->x + 10.0f, center->y};
    window_drag_motion(env, pos, (ImVec2){10.0f, 0.0f});
    window_drag_frame(env, value, button, center);
    return !before_moving && env->gui.window_state.infinite_drag;
}

// Dragging a value goes on past the window edge, where relative mode keeps the position. The
// offscreen driver has no relative mode, so this checks what the app makes of the motion
TEST(infinite_drag) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if(!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        PLAT_LOG_W("Test", "No video, skipping: %s", SDL_GetError());
        return;
    }
    window_env_t env;
    window_env_init(&env);
    env.gui.window = SDL_CreateWindow("test", 1280, 720, 0);
    CHECK(env.gui.window != NULL);
    if(env.gui.window == NULL) {
        window_env_free(&env);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return;
    }
    ImGui_ImplSDL3_InitForOther(env.gui.window);

    int32_t value = 0;
    ImVec2 center;
    // Other items stay as they are, like dragging off a button to not press it
    const bool button_started = window_drag_start(&env, &value, true, &center);
    window_drag_button(&env, false, center);
    window_drag_frame(&env, &value, true, &center);
    const bool started = window_drag_start(&env, &value, false, &center);
    // SDL keeps the position at the edge and only the relative motion goes on
    const ImVec2 edge = {1279.0f, center.y};
    for(int32_t i = 0; i < 10; i++) {
        window_drag_motion(&env, edge, (ImVec2){100.0f, 0.0f});
        window_drag_frame(&env, &value, false, &center);
    }
    const int32_t dragged = value;
    const float32_t past_edge = env.gui.io->MousePos.x;
    window_drag_button(&env, false, edge);
    window_drag_frame(&env, &value, false, &center);
    const bool stopped = !env.gui.window_state.infinite_drag;
    window_drag_frame(&env, &value, false, &center);
    const ImVec2 back = env.gui.io->MousePos;

    ImGui_ImplSDL3_Shutdown();
    SDL_DestroyWindow(env.gui.window);
    window_env_free(&env);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    CHECK(!button_started);
    CHECK(started);
    // 10 px then 10 times 100 px, the edge would have stopped it under 300
    CHECK_INT(dragged, 1010);
    CHECK_FLOAT(past_edge, center.x + 1010.0f);
    CHECK(stopped);
    // Back where the drag began
    CHECK_FLOAT(back.x, center.x);
    CHECK_FLOAT(back.y, center.y);
}

// Why the gui can't start is shown to the user
TEST(backend_error) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "nonexistent");
    gui_t gui = {0};
    m_string_t error;
    m_string_init(error);
    const bool ok = gui_backend_init(&gui, error);
    const bool explained = strstr(m_string_get_cstr(error), "Can't connect to the display") !=
                           NULL;
    m_string_clear(error);
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    CHECK(!ok);
    CHECK(explained);
}
