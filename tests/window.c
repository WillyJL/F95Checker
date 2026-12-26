#define TEST_SUITE "window"
#include "test.h"

#include "gui/fonts.h"
#include "gui/ini.h"
#include "gui/window.h"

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
    env->app = app_init(env->dir);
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
    m_string_set(ini, "[Window][A]\nSize=1,2\n");
    gui_ini_add_point(ini, "ScreenPos", (SDL_Point){-5, 6});
    CHECK_MSTR(ini, "[Window][A]\nSize=1,2\n");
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
