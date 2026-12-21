#define TEST_SUITE "widgets"
#include "test.h"

#include "gui/ui/_ui.h"
#include "gui/ui/ui.h"

// ImGui without a window or renderer, enough to inspect what widgets draw
typedef struct {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
} widgets_env_t;

static void widgets_env_init(widgets_env_t* env) {
    env->dir = test_temp_dir_init();
    env->app = app_init(env->dir);
    env->gui = (gui_t){.app = env->app};
    ImGui_CreateContext(NULL);
    env->gui.io = ImGui_GetIO();
    env->gui.style = ImGui_GetStyle();
    env->gui.io->IniFilename = NULL;
    env->gui.io->DisplaySize = (ImVec2){1280.0f, 720.0f};
    env->gui.io->DeltaTime = 1.0f / 60.0f;
    env->gui.io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    env->gui.fonts.base = env->gui.fonts.mono = ImFontAtlas_AddFontDefaultBitmap(
        env->gui.io->Fonts,
        NULL);
    gui_ui_init(&env->gui);
    gui_ui_apply_styles(&env->gui);
}

static void widgets_env_free(widgets_env_t* env) {
    ImVector_ImTextureDataPtr* textures = &ImGui_GetPlatformIO()->Textures;
    for(int32_t i = 0; i < textures->Size; i++) {
        ImTextureData_SetStatus(textures->Data[i], ImTextureStatus_Destroyed);
    }
    gui_ui_free(&env->gui);
    ImGui_DestroyContext(NULL);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

// Whether anything drawn since vtx_start has this color
static bool widgets_drew_color(int32_t vtx_start, ImColor4 color) {
    const ImU32 col = ImGui_GetColorU32ImVec4(color);
    const ImVector_ImDrawVert* vtx = &ImGui_GetWindowDrawList()->VtxBuffer;
    for(int32_t i = vtx_start; i < vtx->Size; i++) {
        if(vtx->Data[i].col == col) return true;
    }
    return false;
}

TEST(checkbox_colors) {
    widgets_env_t env;
    widgets_env_init(&env);
    const ImColor4 accent = env.app->settings->style_accent;
    const ImColor4 bg = env.app->settings->style_bg;

    ImGui_NewFrame();
    // New windows start without a size, so anything past the first item would be clipped
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env.gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    bool checked = true;

    // Checked is filled with the accent and the mark cut out of it with the background
    int32_t vtx_start = ImGui_GetWindowDrawList()->VtxBuffer.Size;
    gui_ui_checkbox(&env.gui, "###patched", &checked);
    const bool patched_frame = widgets_drew_color(vtx_start, accent);
    const bool patched_mark = widgets_drew_color(vtx_start, bg);

    // Plain checkboxes are left with the background and an accent mark
    vtx_start = ImGui_GetWindowDrawList()->VtxBuffer.Size;
    ImGui_Checkbox("###plain", &checked);
    const bool plain_frame = widgets_drew_color(vtx_start, bg);
    const bool plain_mark = widgets_drew_color(vtx_start, accent);

    ImGui_End();
    ImGui_EndFrame();
    widgets_env_free(&env);

    CHECK(patched_frame);
    CHECK(patched_mark);
    CHECK(plain_frame);
    CHECK(plain_mark);
}

typedef struct {
    widgets_env_t env;
    float32_t value;
    bool done;
    ImVec2 pos;
    float32_t star_width;
} rating_env_t;

static void rating_frame(rating_env_t* r) {
    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(r->env.gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    r->pos = ImGui_GetCursorScreenPos();
    r->star_width = ImGui_CalcTextSize(mdi_star).x;
    r->done = gui_ui_rating(&r->env.gui, "###rating", &r->value) || r->done;
    ImGui_End();
    ImGui_EndFrame();
}

// Somewhere in a star, 0.25 is its left half and 0.75 its right half
static void rating_click(rating_env_t* r, float32_t stars) {
    rating_frame(r);
    ImGuiIO_AddMousePosEvent(r->env.gui.io, r->pos.x + stars * r->star_width, r->pos.y + 2.0f);
    rating_frame(r);
    ImGuiIO_AddMouseButtonEvent(r->env.gui.io, 0, true);
    rating_frame(r);
    ImGuiIO_AddMouseButtonEvent(r->env.gui.io, 0, false);
    rating_frame(r);
}

TEST(rating_click) {
    rating_env_t r = {};
    widgets_env_init(&r.env);

    rating_click(&r, 2.75f);
    const float32_t full = r.value;
    const bool full_done = r.done;
    rating_click(&r, 1.25f);
    const float32_t half = r.value;
    // Clicking the current rating resets it
    rating_click(&r, 1.25f);
    const float32_t reset = r.value;

    // Negative sets from nothing
    r.value = -1.0f;
    rating_click(&r, 4.75f);
    const float32_t from_negative = r.value;

    widgets_env_free(&r.env);
    CHECK_FLOAT(full, 3.0f);
    CHECK(full_done);
    CHECK_FLOAT(half, 1.5f);
    CHECK_FLOAT(reset, 0.0f);
    CHECK_FLOAT(from_negative, 5.0f);
}

TEST(set_finished_installed_events) {
    widgets_env_t env;
    widgets_env_init(&env);
    game_t* game = app_game_create(env.app, 1);
    m_string_set(game->version, "1.0");
    game->updated = true;

    // Only actual changes add events, setting many at once can hit games that already were
    gui_ui_game_set_finished(&env.gui, game, true);
    gui_ui_game_set_finished(&env.gui, game, true);
    gui_ui_game_set_installed(&env.gui, game, true);
    gui_ui_game_set_installed(&env.gui, game, true);
    gui_ui_game_set_finished(&env.gui, game, false);
    gui_ui_game_set_installed(&env.gui, game, false);
    const size_t events = game_timeline_event_list_size(game->timeline_events);
    const bool updated = game->updated;
    const bool empty = m_string_empty_p(game->finished) && m_string_empty_p(game->installed);

    widgets_env_free(&env);
    CHECK_INT(events, 2);
    CHECK(!updated);
    CHECK(empty);
}
