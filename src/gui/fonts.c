#include "fonts.h"

#include <dcimgui/dcimgui_freetype.h>
#include <dcimgui/dcimgui_internal.h>
#include <fonts/fonts.h>

#define PFX "Gui"

// Default ignorable codepoints (Unicode DerivedCoreProperties.txt), drawn as nothing instead of the
// fallback character. Without text shaping the variation selectors and zero width joiners in emoji
// sequences would show up otherwise, emoji fonts don't map them all. Other sources exclude them, so
// fonts that draw some, like the soft hyphen, don't.
// clang-format off
static const ImWchar gui_fonts_ignorable[] = {
    0x00ad, 0x00ad,
    0x034f, 0x034f,
    0x061c, 0x061c,
    0x115f, 0x1160,
    0x17b4, 0x17b5,
    0x180b, 0x180f,
    0x200b, 0x200f,
    0x202a, 0x202e,
    0x2060, 0x206f,
    0x3164, 0x3164,
    0xfe00, 0xfe0f,
    0xfeff, 0xfeff,
    0xffa0, 0xffa0,
    0xfff0, 0xfff8,
    0x1bca0, 0x1bca3,
    0x1d173, 0x1d17a,
    0xe0000, 0xe0fff,
    0,
};
// clang-format on

// Same defaults as the C++ constructor
#define GUI_FONTS_CONFIG_DEFAULTS                                                    \
    .GlyphMaxAdvanceX = FLT_MAX, .ExtraSizeScale = 1.0f, .RasterizerMultiply = 1.0f, \
    .RasterizerDensity = 1.0f
#define gui_fonts_config(size, ...)                                                               \
    (ImFontConfig) {                                                                              \
        .SizePixels = size, GUI_FONTS_CONFIG_DEFAULTS, .GlyphExcludeRanges = gui_fonts_ignorable, \
        __VA_ARGS__                                                                               \
    }

// Glyphs are rasterized when first used, at the size and pixel density they are drawn with. The
// size here is what ImGui_PushFont() uses, and what merged fonts are scaled relative to.
#define gui_fonts_add(gui, font_name, size, ...) \
    ImFontAtlas_AddFontFromMemoryCompressedTTF(  \
        (gui)->io->Fonts,                        \
        font_##font_name##_compressed_data,      \
        font_##font_name##_compressed_size,      \
        size,                                    \
        &gui_fonts_config(size, __VA_ARGS__),    \
        NULL)

#define GUI_FONTS_TEXT .OversampleH = 2, .OversampleV = 2, .GlyphOffset.y = -0.5f

static int gui_fonts_invisible_glyph_index(
    ImFontAtlas* atlas,
    ImFontConfig* src,
    ImWchar codepoint) {
    (void)atlas;
    (void)src;
    for(const ImWchar* range = gui_fonts_ignorable; range[0] != 0; range += 2) {
        if(codepoint >= range[0] && codepoint <= range[1]) return 1;
    }
    return 0;
}

static bool gui_fonts_invisible_load_glyph(
    ImFontAtlas* atlas,
    ImFontConfig* src,
    ImFontBaked* baked,
    void* baked_data,
    int glyph_index,
    ImFontGlyph* out_glyph,
    float* out_advance_x) {
    (void)atlas;
    (void)src;
    (void)baked;
    (void)baked_data;
    (void)glyph_index;
    if(out_advance_x != NULL) {
        *out_advance_x = 0.0f;
    } else {
        out_glyph->AdvanceX = 0.0f;
    }
    return true;
}

static const ImFontLoader gui_fonts_invisible_loader = {
    .Name = "Invisible",
    .FontSrcGetGlyphIndexFromCodepoint = gui_fonts_invisible_glyph_index,
    .FontBakedLoadGlyph = gui_fonts_invisible_load_glyph,
};

static void gui_fonts_invisible(gui_t* gui, float32_t size) {
    ImFontConfig config = {
        GUI_FONTS_CONFIG_DEFAULTS,
        .MergeMode = true,
        .SizePixels = size,
        .FontLoader = &gui_fonts_invisible_loader,
        .Name = "Invisible",
    };
    plat_assert(ImFontAtlas_AddFont(gui->io->Fonts, &config) != NULL);
}

// More glyphs and icons, for the font added last. Earlier fonts have priority.
static void gui_fonts_merge(gui_t* gui, float32_t size, float32_t icons_size) {
    gui_fonts_add(gui, notosans_regular, size, .MergeMode = true, GUI_FONTS_TEXT);
    gui_fonts_add(
        gui,
        materialdesignicons_webfont,
        icons_size,
        .MergeMode = true,
        .GlyphOffset.y = +1.0f);
}

void gui_fonts_init(gui_t* gui) {
    // Snaps glyphs to the pixel grid vertically only, closest to how the stb_truetype rasterizer
    // of the Python version looked while staying sharp
    gui->io->Fonts->FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;

    gui->fonts.base = gui_fonts_add(gui, karla_regular, 18.0f, GUI_FONTS_TEXT);
    gui_fonts_invisible(gui, 18.0f);
    gui_fonts_merge(gui, 18.0f, 18.0f);
    gui_fonts_add(gui, custom_mixin, 18.0f, .MergeMode = true);

    gui->fonts.bold = gui_fonts_add(gui, karla_bold, 22.0f, GUI_FONTS_TEXT);
    gui_fonts_invisible(gui, 22.0f);
    gui_fonts_merge(gui, 22.0f, 18.0f);

    gui->fonts.big = gui_fonts_add(gui, karla_bold, 32.0f, GUI_FONTS_TEXT);
    gui_fonts_invisible(gui, 32.0f);
    gui_fonts_merge(gui, 32.0f, 28.0f);

    gui->fonts.mono = gui_fonts_add(
        gui,
        jetbrainsmono_regular,
        17.0f,
        .OversampleH = 2,
        .OversampleV = 2);
    gui_fonts_invisible(gui, 17.0f);

    PLAT_LOG_T(PFX, "Loaded fonts");
}

void gui_fonts_free(gui_t* gui) {
    ImFontAtlas_Clear(gui->io->Fonts);
}
