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

// System fallbacks are looked up unless some are given
static void fonts_env_context_init(fonts_env_t* env, const sysfont_fallbacks_t* fallbacks) {
    ImGui_CreateContext(NULL);
    env->gui.io = ImGui_GetIO();
    env->gui.style = ImGui_GetStyle();
    env->gui.io->IniFilename = NULL;
    env->gui.io->DisplaySize = (ImVec2){1280.0f, 720.0f};
    env->gui.io->DeltaTime = 1.0f / 60.0f;
    env->gui.io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    if(fallbacks != NULL) {
        env->gui.fonts.fallbacks = *fallbacks;
        gui_fonts_load(&env->gui);
    } else {
        gui_fonts_init(&env->gui);
    }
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

static void fonts_env_init(fonts_env_t* env, const sysfont_fallbacks_t* fallbacks) {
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
    fonts_env_context_init(env, fallbacks);
}

static void fonts_env_free(fonts_env_t* env) {
    fonts_env_context_free(env);
    app_free(env->app);
    test_temp_dir_free(env->dir);
}

TEST(glyphs_and_sizes) {
    fonts_env_t env;
    fonts_env_init(&env, NULL);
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

// A bundled font as fallback, the mono font is the only one without it
static sysfont_fallbacks_t fonts_test_fallbacks(sysfont_weight_t weight) {
    sysfont_fallbacks_t fallbacks = {0};
    sysfont_t* font = &fallbacks.fonts[weight][fallbacks.count[weight]++];
    font->path = plat_path_init(TEST_FONTS_DIR);
    plat_path_join(font->path, "materialdesignicons-webfont.7.4.47.ttf");
    font->data = plat_path_map(font->path, &font->size);
    return fallbacks;
}

// The embedded fonts are read in place, not copied for every size they're added at
TEST(embedded_not_copied) {
    fonts_env_t env;
    fonts_env_init(&env, NULL);
    const ImVector_ImFontConfig* sources = &env.gui.io->Fonts->Sources;
    const int32_t count = sources->Size;
    int32_t owned = 0;
    for(int32_t i = 0; i < count; i++) {
        owned += sources->Data[i].FontDataOwnedByAtlas;
    }
    fonts_env_free(&env);
    CHECK(count > 0);
    CHECK_INT(owned, 0);
}

TEST(fallbacks_by_weight) {
    for(sysfont_weight_t weight = 0; weight < _SYSFONT_WEIGHT_COUNT; weight++) {
        sysfont_fallbacks_t fallbacks = fonts_test_fallbacks(weight);
        CHECK(fallbacks.fonts[weight][0].data != NULL);
        fonts_env_t env;
        fonts_env_init(&env, &fallbacks);
        ImGui_NewFrame();
        const bool regular = weight == SYSFONT_WEIGHT_REGULAR;
        const bool in_mono = ImFont_IsGlyphInFont(env.gui.fonts.mono, mdi_char_min);
        ImFontBaked* baked = ImFont_GetFontBaked(env.gui.fonts.mono, 17.0f);
        const ImFontGlyph* glyph = ImFontBaked_FindGlyph(baked, mdi_char_min);
        const bool drawn = glyph->Codepoint == mdi_char_min && glyph->Visible;
        ImGui_EndFrame();
        fonts_env_free(&env);
        CHECK(in_mono == regular);
        CHECK(drawn == regular);
    }
}

TEST(system_emoji) {
    fonts_env_t env;
    fonts_env_init(&env, NULL);
    const sysfont_fallbacks_t* fallbacks = &env.gui.fonts.fallbacks;
    bool color = false;
    for(size_t i = 0; i < fallbacks->count[SYSFONT_WEIGHT_REGULAR]; i++) {
        color = color || fallbacks->fonts[SYSFONT_WEIGHT_REGULAR][i].color;
    }
    if(!color) {
        PLAT_LOG_W(TEST_SUITE, "No color emoji font on this system, skipping");
        fonts_env_free(&env);
        return;
    }

    ImGui_NewFrame();
    const float32_t size = 18.0f;
    ImFontBaked* baked = ImFont_GetFontBakedEx(env.gui.fonts.base, size, 2.0f);
    const ImFontGlyph emoji = *ImFontBaked_FindGlyph(baked, 0x1f600);
    ImGui_EndFrame();
    fonts_env_free(&env);

    CHECK_INT(emoji.Codepoint, 0x1f600);
    CHECK(emoji.Visible);
    CHECK(emoji.Colored);
    CHECK(emoji.AdvanceX > size * 0.5f && emoji.AdvanceX < size * 1.5f);
    CHECK(emoji.X1 - emoji.X0 > size * 0.5f && emoji.X1 - emoji.X0 < size * 1.5f);
    CHECK(emoji.Y1 - emoji.Y0 > size * 0.5f && emoji.Y1 - emoji.Y0 < size * 1.5f);
}

TEST(ignorables_invisible) {
    fonts_env_t env;
    fonts_env_init(&env, &(sysfont_fallbacks_t){0});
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

TEST(mdi_names) {
    CHECK(mdi_names_count > 1000);
    bool found = false;
    for(size_t i = 0; i < mdi_names_count; i++) {
        if(i > 0) {
            CHECK(strcmp(mdi_names[i - 1].name, mdi_names[i].name) < 0);
        }
        if(strcmp(mdi_names[i].name, "heart-box") == 0) {
            found = strcmp(mdi_names[i].icon, mdi_heart_box) == 0;
        }
    }
    CHECK(found);
}
