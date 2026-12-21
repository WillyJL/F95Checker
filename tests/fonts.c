#define TEST_SUITE "fonts"
#include "test.h"

#include "gui/fonts.h"
#include "gui/ui/ui.h"

// ImGui without a window or renderer
typedef struct {
    plat_path_t* dir;
    app_t* app;
    gui_t gui;
} fonts_env_t;

static void fonts_env_context_init(fonts_env_t* env) {
    ImGui_CreateContext(NULL);
    env->gui.io = ImGui_GetIO();
    env->gui.style = ImGui_GetStyle();
    env->gui.io->IniFilename = NULL;
    env->gui.io->DisplaySize = (ImVec2){1280.0f, 720.0f};
    env->gui.io->DeltaTime = 1.0f / 60.0f;
    env->gui.io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    gui_fonts_init(&env->gui);
}

static void fonts_env_context_free(fonts_env_t* env) {
    // There is no renderer that could still be using them
    ImVector_ImTextureDataPtr* textures = &ImGui_GetPlatformIO()->Textures;
    for(int32_t i = 0; i < textures->Size; i++) {
        ImTextureData_SetStatus(textures->Data[i], ImTextureStatus_Destroyed);
    }
    gui_fonts_free(&env->gui);
    ImGui_DestroyContext(NULL);
}

static void fonts_env_init(fonts_env_t* env) {
    env->dir = test_temp_dir_init();
    env->app = app_init(env->dir);
    env->gui = (gui_t){.app = env->app};
    fonts_env_context_init(env);
}

static void fonts_env_free(fonts_env_t* env) {
    fonts_env_context_free(env);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

TEST(glyphs_and_sizes) {
    fonts_env_t env;
    fonts_env_init(&env);
    gui_ui_init(&env.gui);
    env.app->settings->interface_scaling = 1.5f;
    gui_ui_apply_styles(&env.gui);

    ImGui_NewFrame();
    const struct {
        ImFont* font;
        float32_t size;
        bool merged;
    } fonts[] = {
        {env.gui.fonts.base, 18.0f, true},
        {env.gui.fonts.bold, 22.0f, true},
        {env.gui.fonts.big, 32.0f, true},
        {env.gui.fonts.mono, 17.0f, false},
    };
    CHECK_FLOAT(ImGui_GetFontSize(), 18.0f * 1.5f);
    for(size_t i = 0; i < ARRAY_LEN(fonts); i++) {
        ImGui_PushFont(fonts[i].font);
        // Dear ImGui rounds it
        CHECK_FLOAT(ImGui_GetFontSize(), roundf(fonts[i].size * 1.5f));
        ImGui_PopFont();
        CHECK(ImFont_IsGlyphInFont(fonts[i].font, 'a'));
        if(fonts[i].merged) {
            CHECK(ImFont_IsGlyphInFont(fonts[i].font, 0x1ef9)); // Only in Noto Sans
            CHECK(ImFont_IsGlyphInFont(fonts[i].font, mdi_char_min));
        }
    }
    CHECK(ImFont_IsGlyphInFont(env.gui.fonts.base, 0x3000));
    ImGui_EndFrame();
    gui_ui_free(&env.gui);
    fonts_env_free(&env);
}

TEST(ignorables_invisible) {
    fonts_env_t env;
    fonts_env_init(&env);
    ImGui_NewFrame();
    ImFont* fonts[] =
        {env.gui.fonts.base, env.gui.fonts.bold, env.gui.fonts.big, env.gui.fonts.mono};
    // Variation selector, zero width joiner, tag, soft hyphen that JetBrains Mono would draw
    const ImWchar ignorables[] = {0xfe0f, 0x200d, 0xe0067, 0x00ad};
    bool invisible = true;
    for(size_t i = 0; i < ARRAY_LEN(fonts); i++) {
        ImFontBaked* baked = ImFont_GetFontBaked(fonts[i], 18.0f);
        for(size_t j = 0; j < ARRAY_LEN(ignorables); j++) {
            const ImFontGlyph* glyph = ImFontBaked_FindGlyph(baked, ignorables[j]);
            if(glyph->Codepoint != ignorables[j] || glyph->Visible || glyph->AdvanceX != 0.0f) {
                PLAT_LOG_E(TEST_SUITE, "Font %zu draws U+%04X", i, ignorables[j]);
                invisible = false;
            }
        }
    }
    ImGui_EndFrame();
    fonts_env_free(&env);
    CHECK(invisible);
}
