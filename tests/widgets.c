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
