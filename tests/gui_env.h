#pragma once

#include "test.h"

#include "gui/images.h"
#include "gui/ui/_ui.h"
#include "gui/ui/ui.h"

#include <dcimgui/dcimgui_internal.h>

// Headless Dear ImGui with an app in a temp dir, for testing ui components
typedef struct gui_env_t {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
    // Draws inside a full size window each frame, can be NULL
    void (*draw)(struct gui_env_t* env);
    // For the test's own state
    void* ctx;
} gui_env_t;

static inline void gui_env_frame(gui_env_t* env) {
    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env->gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    if(env->draw != NULL) {
        env->draw(env);
    }
    ImGui_End();
    ImGui_Render();
#ifdef IMGUI_DEBUG_HIGHLIGHT_ALL_ID_CONFLICTS
    // Highlighted when submitted twice in the same frame, which is checked for every item in debug
    const ImGuiStorage* conflicts = &ImGui_GetCurrentContext()->DebugDrawIdConflictsHighlightSet;
    for(int32_t i = 0; i < conflicts->Data.Size; i++) {
        if(conflicts->Data.Data[i].val_i == ImGui_GetFrameCount()) {
            test_fail(
                __FILE__,
                __LINE__,
                "Conflicting ImGui id 0x%08X",
                conflicts->Data.Data[i].key);
        }
    }
#endif
    ImVector_ImTextureDataPtr* textures = ImGui_GetDrawData()->Textures;
    for(int32_t i = 0; textures != NULL && i < textures->Size; i++) {
        ImTextureData* texture = textures->Data[i];
        if(texture->Status == ImTextureStatus_WantDestroy) {
            ImTextureData_SetTexID(texture, 0);
            ImTextureData_SetStatus(texture, ImTextureStatus_Destroyed);
        } else if(texture->Status != ImTextureStatus_Destroyed) {
            ImTextureData_SetTexID(texture, 1);
            ImTextureData_SetStatus(texture, ImTextureStatus_OK);
        }
    }
}

static inline void gui_env_frames(gui_env_t* env, int32_t count) {
    for(int32_t i = 0; i < count; i++) {
        gui_env_frame(env);
    }
}

// Presses and releases a key, with a frame for each and one more to settle
static inline void gui_env_key(gui_env_t* env, ImGuiKey key) {
    ImGuiIO_AddKeyEvent(env->gui.io, key, true);
    gui_env_frame(env);
    ImGuiIO_AddKeyEvent(env->gui.io, key, false);
    gui_env_frames(env, 2);
}

static inline void gui_env_init(gui_env_t* env, void (*draw)(gui_env_t* env)) {
    env->dir = test_temp_dir_init();
    env->app = app_init(env->dir, NULL);
    // Clicking around must never open anything for real
    env->app->open_util = "true";
    // Never the real integrated browser
    env->app->webview_exe = "true";
    // Never the real port, a real instance may be running
    env->app->rpc_port = 0;
    // Never real desktop notifications
    env->app->notify_bus = "";
    env->gui = (gui_t){.app = env->app};
    env->draw = draw;
    env->ctx = NULL;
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
    gui_images_init(&env->gui);
    gui_ui_apply_styles(&env->gui);
}

static inline void gui_env_free(gui_env_t* env) {
    ImVector_ImTextureDataPtr* textures = &ImGui_GetPlatformIO()->Textures;
    for(int32_t i = 0; i < textures->Size; i++) {
        ImTextureData_SetStatus(textures->Data[i], ImTextureStatus_Destroyed);
    }
    gui_images_free(&env->gui);
    gui_ui_free(&env->gui);
    ImGui_DestroyContext(NULL);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}
