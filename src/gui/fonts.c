#include "fonts.h"

#include <dcimgui/dcimgui_freetype.h>
#include <fonts/fonts.h>

#define PFX "Gui"

// Glyphs are rasterized when first used, at the size and pixel density they are drawn with. The
// size here is what ImGui_PushFont() uses, and what merged fonts are scaled relative to.
#define gui_fonts_add(gui, font_name, size, ...) \
    ImFontAtlas_AddFontFromMemoryCompressedTTF(  \
        (gui)->io->Fonts,                        \
        font_##font_name##_compressed_data,      \
        font_##font_name##_compressed_size,      \
        size,                                    \
        &(const ImFontConfig){                   \
            .GlyphMaxAdvanceX = FLT_MAX,         \
            .ExtraSizeScale = 1.0f,              \
            .RasterizerMultiply = 1.0f,          \
            .RasterizerDensity = 1.0f,           \
            __VA_ARGS__},                        \
        NULL)

#define GUI_FONTS_TEXT .OversampleH = 2, .OversampleV = 2, .GlyphOffset.y = -0.5f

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
    gui_fonts_merge(gui, 18.0f, 18.0f);
    gui_fonts_add(gui, custom_mixin, 18.0f, .MergeMode = true);

    gui->fonts.bold = gui_fonts_add(gui, karla_bold, 22.0f, GUI_FONTS_TEXT);
    gui_fonts_merge(gui, 22.0f, 18.0f);

    gui->fonts.big = gui_fonts_add(gui, karla_bold, 32.0f, GUI_FONTS_TEXT);
    gui_fonts_merge(gui, 32.0f, 28.0f);

    gui->fonts.mono = gui_fonts_add(
        gui,
        jetbrainsmono_regular,
        17.0f,
        .OversampleH = 2,
        .OversampleV = 2);

    PLAT_LOG_T(PFX, "Loaded fonts");
}

void gui_fonts_free(gui_t* gui) {
    ImFontAtlas_Clear(gui->io->Fonts);
}
