#include "fonts.h"

#include <dcimgui/dcimgui_freetype.h>
#include <dcimgui/dcimgui_internal.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H

#define PFX "Gui"

// Used in place by the atlas, without a copy per size
static const uint8_t gui_fonts_karla_regular_ttf[] = {
#embed "../../resources/fonts/Karla-Regular.27.09.2023.ttf"
};
static const uint8_t gui_fonts_karla_bold_ttf[] = {
#embed "../../resources/fonts/Karla-Bold.27.09.2023.ttf"
};
static const uint8_t gui_fonts_notosans_regular_ttf[] = {
#embed "../../resources/fonts/NotoSans-Regular.27.02.2014.ttf"
};
static const uint8_t gui_fonts_jetbrainsmono_regular_ttf[] = {
#embed "../../resources/fonts/JetBrainsMono-Regular.1ss02-0calt.2.304.ttf"
};
static const uint8_t gui_fonts_custom_mixin_ttf[] = {
#embed "../../resources/fonts/custom-mixin.ttf"
};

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
#define gui_fonts_add(gui, font_name, size, ...)                             \
    ImFontAtlas_AddFontFromMemoryTTF(                                        \
        (gui)->io->Fonts,                                                    \
        (void*)(uintptr_t)gui_fonts_##font_name##_ttf,                       \
        (int)sizeof(gui_fonts_##font_name##_ttf),                            \
        size,                                                                \
        &gui_fonts_config(size, .FontDataOwnedByAtlas = false, __VA_ARGS__), \
        NULL)

#define GUI_FONTS_TEXT .OversampleH = 2, .OversampleV = 2, .GlyphOffset.y = -0.5f

// FreeType can't scale bitmap glyphs, which color emoji fonts like Noto Color Emoji (CBDT) and
// Apple Color Emoji (sbix) have, at a few fixed sizes. This loader picks the largest size and
// scales it down itself. Only used for merged fonts.
typedef struct {
    FT_Library library;
    FT_Face face;
    // Pixel height the selected size was designed for, like the size ImGui gives other fonts
    float32_t height;
} gui_fonts_bitmap_t;

GUI_IMGUI_CALLBACK static bool gui_fonts_bitmap_src_init(ImFontAtlas* atlas, ImFontConfig* src) {
    (void)atlas;
    plat_assert(src->MergeMode);
    gui_fonts_bitmap_t* bitmap = calloc(1, sizeof(gui_fonts_bitmap_t));
    bool ok = FT_Init_FreeType(&bitmap->library) == 0;
    ok = ok && FT_New_Memory_Face(
                   bitmap->library,
                   src->FontData,
                   src->FontDataSize,
                   src->FontNo,
                   &bitmap->face) == 0;
    ok = ok && FT_Select_Charmap(bitmap->face, FT_ENCODING_UNICODE) == 0;
    ok = ok && bitmap->face->num_fixed_sizes > 0;
    if(ok) {
        FT_Int largest = 0;
        for(FT_Int i = 1; i < bitmap->face->num_fixed_sizes; i++) {
            if(bitmap->face->available_sizes[i].y_ppem >
               bitmap->face->available_sizes[largest].y_ppem) {
                largest = i;
            }
        }
        ok = FT_Select_Size(bitmap->face, largest) == 0;
    }
    if(ok) {
        const FT_Size_Metrics* metrics = &bitmap->face->size->metrics;
        bitmap->height = (float32_t)(metrics->ascender - metrics->descender) / 64.0f;
        ok = bitmap->height > 0.0f;
    }
    if(!ok) {
        if(bitmap->face != NULL) FT_Done_Face(bitmap->face);
        if(bitmap->library != NULL) FT_Done_FreeType(bitmap->library);
        free(bitmap);
        return false;
    }
    src->FontLoaderData = bitmap;
    return true;
}

GUI_IMGUI_CALLBACK static void gui_fonts_bitmap_src_destroy(ImFontAtlas* atlas, ImFontConfig* src) {
    (void)atlas;
    // Clearing fonts destroys sources twice, with the builder and with the input data
    gui_fonts_bitmap_t* bitmap = src->FontLoaderData;
    if(bitmap == NULL) return;
    FT_Done_Face(bitmap->face);
    FT_Done_FreeType(bitmap->library);
    free(bitmap);
    src->FontLoaderData = NULL;
}

GUI_IMGUI_CALLBACK static int gui_fonts_bitmap_glyph_index(
    ImFontAtlas* atlas,
    ImFontConfig* src,
    ImWchar codepoint) {
    (void)atlas;
    gui_fonts_bitmap_t* bitmap = src->FontLoaderData;
    return (int)FT_Get_Char_Index(bitmap->face, codepoint);
}

GUI_IMGUI_CALLBACK static bool gui_fonts_bitmap_contains(
    ImFontAtlas* atlas,
    ImFontConfig* src,
    int glyph_index) {
    (void)atlas;
    gui_fonts_bitmap_t* bitmap = src->FontLoaderData;
    return glyph_index > 0 && glyph_index < bitmap->face->num_glyphs;
}

// Area average of premultiplied BGRA, so edges blend with transparency correctly, then converted
// to straight RGBA like ImGui expects
static void gui_fonts_bitmap_scale(
    const FT_Bitmap* in,
    uint32_t* out,
    int32_t out_w,
    int32_t out_h) {
    const float32_t step_x = (float32_t)in->width / (float32_t)out_w;
    const float32_t step_y = (float32_t)in->rows / (float32_t)out_h;
    for(int32_t y = 0; y < out_h; y++) {
        const float32_t y0 = (float32_t)y * step_y;
        const float32_t y1 = y0 + step_y;
        for(int32_t x = 0; x < out_w; x++) {
            const float32_t x0 = (float32_t)x * step_x;
            const float32_t x1 = x0 + step_x;
            float32_t sum[4] = {0};
            float32_t area = 0.0f;
            for(uint32_t sy = (uint32_t)y0; sy < in->rows && (float32_t)sy < y1; sy++) {
                const float32_t cover_y = MIN((float32_t)sy + 1.0f, y1) - MAX((float32_t)sy, y0);
                const uint8_t* row = in->buffer + (ptrdiff_t)sy * in->pitch;
                for(uint32_t sx = (uint32_t)x0; sx < in->width && (float32_t)sx < x1; sx++) {
                    const float32_t cover = cover_y * (MIN((float32_t)sx + 1.0f, x1) -
                                                       MAX((float32_t)sx, x0));
                    for(size_t c = 0; c < 4; c++) {
                        sum[c] += (float32_t)row[sx * 4 + c] * cover;
                    }
                    area += cover;
                }
            }
            const float32_t a = area > 0.0f ? sum[3] / area : 0.0f;
            uint8_t rgba[4] = {0, 0, 0, (uint8_t)roundf(MIN(a, 255.0f))};
            if(a > 0.0f) {
                for(size_t c = 0; c < 3; c++) {
                    // BGRA to RGBA and undo premultiplication
                    rgba[2 - c] = (uint8_t)roundf(MIN(sum[c] / area * 255.0f / a, 255.0f));
                }
            }
            memcpy(&out[y * out_w + x], rgba, sizeof(rgba));
        }
    }
}

GUI_IMGUI_CALLBACK static bool gui_fonts_bitmap_load_glyph(
    ImFontAtlas* atlas,
    ImFontConfig* src,
    ImFontBaked* baked,
    void* baked_data,
    int glyph_index,
    ImFontGlyph* out_glyph,
    float* out_advance_x) {
    (void)baked_data;
    gui_fonts_bitmap_t* bitmap = src->FontLoaderData;
    const float32_t ref_size = baked->OwnerFont->Sources.Data[0]->SizePixels;
    const float32_t size = baked->Size * src->SizePixels / ref_size * src->ExtraSizeScale;
    const float32_t density = src->RasterizerDensity * baked->RasterizerDensity;
    // Rasterized pixels per bitmap pixel, and logical units per bitmap pixel
    const float32_t scale = size * density / bitmap->height;
    const float32_t to_logical = size / bitmap->height;

    // Mapped glyphs without a bitmap are format characters that draw nothing
    if(FT_Load_Glyph(bitmap->face, (FT_UInt)glyph_index, FT_LOAD_COLOR) != 0) {
        if(out_advance_x != NULL) {
            *out_advance_x = 0.0f;
        } else {
            out_glyph->AdvanceX = 0.0f;
        }
        return true;
    }
    const FT_GlyphSlot slot = bitmap->face->glyph;
    const float32_t advance_x = (float32_t)slot->advance.x / 64.0f * to_logical;
    if(out_advance_x != NULL) {
        *out_advance_x = advance_x;
        return true;
    }
    out_glyph->AdvanceX = advance_x;

    const FT_Bitmap* in = &slot->bitmap;
    if(in->pixel_mode != FT_PIXEL_MODE_BGRA || in->width == 0 || in->rows == 0) {
        return true;
    }
    const int32_t w = MAX((int32_t)roundf((float32_t)in->width * scale), 1);
    const int32_t h = MAX((int32_t)roundf((float32_t)in->rows * scale), 1);
    const ImFontAtlasRectId pack_id = ImFontAtlasPackAddRect(atlas, w, h);
    if(pack_id == ImFontAtlasRectId_Invalid) {
        return false;
    }
    uint32_t* pixels = malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    gui_fonts_bitmap_scale(in, pixels, w, h);

    // Same placement as imgui_freetype
    const float32_t offsets_scale = baked->Size / ref_size;
    const float32_t off_x = floorf(src->GlyphOffset.x * offsets_scale + 0.5f);
    const float32_t off_y = floorf(src->GlyphOffset.y * offsets_scale + 0.5f) + baked->Ascent;
    out_glyph->X0 = (float32_t)slot->bitmap_left * to_logical + off_x;
    out_glyph->Y0 = (float32_t)-slot->bitmap_top * to_logical + off_y;
    out_glyph->X1 = out_glyph->X0 + (float32_t)w / density;
    out_glyph->Y1 = out_glyph->Y0 + (float32_t)h / density;
    out_glyph->Visible = true;
    out_glyph->Colored = true;
    out_glyph->PackId = pack_id;
    ImFontAtlasBakedSetFontGlyphBitmap(
        atlas,
        baked,
        src,
        out_glyph,
        ImFontAtlasPackGetRect(atlas, pack_id),
        (const unsigned char*)pixels,
        ImTextureFormat_RGBA32,
        w * (int32_t)sizeof(uint32_t));
    free(pixels);
    return true;
}

static const ImFontLoader gui_fonts_bitmap_loader = {
    .Name = "Bitmap",
    .FontSrcInit = gui_fonts_bitmap_src_init,
    .FontSrcDestroy = gui_fonts_bitmap_src_destroy,
    .FontSrcGetGlyphIndexFromCodepoint = gui_fonts_bitmap_glyph_index,
    .FontSrcContainsGlyph = gui_fonts_bitmap_contains,
    .FontBakedLoadGlyph = gui_fonts_bitmap_load_glyph,
};

GUI_IMGUI_CALLBACK static int gui_fonts_invisible_glyph_index(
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

GUI_IMGUI_CALLBACK static bool gui_fonts_invisible_load_glyph(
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

typedef enum : uint8_t {
    GUI_FONTS_COLOR_NONE,
    // CBDT or sbix, for gui_fonts_bitmap_loader
    GUI_FONTS_COLOR_BITMAP,
    // COLR v0 layers, FreeType draws them
    GUI_FONTS_COLOR_LAYERS,
    // Only formats FreeType can't draw (COLR v1 paints, or SVG without outlines), so it is skipped
    GUI_FONTS_COLOR_UNSUPPORTED,
} gui_fonts_color_t;

static gui_fonts_color_t gui_fonts_color_format(const sysfont_t* font) {
    FT_Library library;
    if(FT_Init_FreeType(&library) != 0) return GUI_FONTS_COLOR_UNSUPPORTED;
    FT_Face face;
    if(FT_New_Memory_Face(library, font->data, (FT_Long)font->size, font->index, &face) != 0) {
        FT_Done_FreeType(library);
        return GUI_FONTS_COLOR_UNSUPPORTED;
    }

    gui_fonts_color_t format = GUI_FONTS_COLOR_NONE;
    FT_ULong length = 0;
    if(FT_Load_Sfnt_Table(face, TTAG_CBDT, 0, NULL, &length) == 0 ||
       FT_Load_Sfnt_Table(face, TTAG_sbix, 0, NULL, &length) == 0) {
        format = GUI_FONTS_COLOR_BITMAP;
    } else if(FT_Load_Sfnt_Table(face, TTAG_COLR, 0, NULL, &length) == 0) {
        // Version and v0 base glyph count, v1 only fonts would draw empty outlines
        uint8_t header[4] = {0};
        length = sizeof(header);
        FT_Load_Sfnt_Table(face, TTAG_COLR, 0, header, &length);
        const uint16_t v0_glyphs = (uint16_t)(header[2] << 8 | header[3]);
        format = v0_glyphs > 0 ? GUI_FONTS_COLOR_LAYERS : GUI_FONTS_COLOR_UNSUPPORTED;
    } else if(!FT_IS_SCALABLE(face)) {
        format = GUI_FONTS_COLOR_UNSUPPORTED;
    }

    FT_Done_Face(face);
    FT_Done_FreeType(library);
    return format;
}

// System fonts for what the bundled ones don't cover, merged last so they have lowest priority
static void gui_fonts_fallbacks(gui_t* gui, sysfont_weight_t weight, float32_t size) {
    const sysfont_fallbacks_t* fallbacks = &gui->fonts.fallbacks;
    for(size_t i = 0; i < fallbacks->count[weight]; i++) {
        const sysfont_t* font = &fallbacks->fonts[weight][i];
        ImFontConfig config = gui_fonts_config(
            size,
            .MergeMode = true,
            .FontData = (void*)font->data,
            .FontDataSize = (int32_t)font->size,
            .FontDataOwnedByAtlas = false,
            .FontNo = font->index,
            .FontLoaderFlags = font->embolden ? ImGuiFreeTypeLoaderFlags_Bold : 0);
        snprintf(config.Name, sizeof(config.Name), "%s", plat_path_name(font->path));
        if(font->color) {
            switch(gui_fonts_color_format(font)) {
            case GUI_FONTS_COLOR_NONE:
                break;
            case GUI_FONTS_COLOR_BITMAP:
                config.FontLoader = &gui_fonts_bitmap_loader;
                break;
            case GUI_FONTS_COLOR_LAYERS:
                config.FontLoaderFlags |= ImGuiFreeTypeLoaderFlags_LoadColor;
                break;
            case GUI_FONTS_COLOR_UNSUPPORTED:
                PLAT_LOG_W(PFX, "Unsupported color font %s", plat_path_cstr(font->path));
                continue;
            }
        }
        if(ImFontAtlas_AddFont(gui->io->Fonts, &config) == NULL) {
            PLAT_LOG_W(PFX, "Can't load font %s", plat_path_cstr(font->path));
        }
    }
}

// More glyphs and icons, for the font added last. Earlier fonts have priority.
static void gui_fonts_merge(gui_t* gui, float32_t size, float32_t icons_size) {
    gui_fonts_add(gui, notosans_regular, size, .MergeMode = true, GUI_FONTS_TEXT);
    ImFontAtlas_AddFontFromMemoryTTF(
        gui->io->Fonts,
        (void*)(uintptr_t)mdi_font_data,
        (int)mdi_font_size,
        icons_size,
        &gui_fonts_config(
            icons_size,
            .FontDataOwnedByAtlas = false,
            .MergeMode = true,
            .GlyphOffset.y = +1.0f),
        NULL);
}

void gui_fonts_init(gui_t* gui) {
    sysfont_fallbacks_init(&gui->fonts.fallbacks);
    gui_fonts_load(gui);
}

void gui_fonts_load(gui_t* gui) {
    // Snaps glyphs to the pixel grid vertically only, closest to how the stb_truetype rasterizer
    // of the Python version looked while staying sharp
    gui->io->Fonts->FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;

    gui->fonts.base = gui_fonts_add(gui, karla_regular, 18.0f, GUI_FONTS_TEXT);
    gui_fonts_invisible(gui, 18.0f);
    gui_fonts_merge(gui, 18.0f, 18.0f);
    gui_fonts_add(gui, custom_mixin, 18.0f, .MergeMode = true);
    gui_fonts_fallbacks(gui, SYSFONT_WEIGHT_REGULAR, 18.0f);

    gui->fonts.bold = gui_fonts_add(gui, karla_bold, 22.0f, GUI_FONTS_TEXT);
    gui_fonts_invisible(gui, 22.0f);
    gui_fonts_merge(gui, 22.0f, 18.0f);
    gui_fonts_fallbacks(gui, SYSFONT_WEIGHT_BOLD, 22.0f);

    gui->fonts.big = gui_fonts_add(gui, karla_bold, 32.0f, GUI_FONTS_TEXT);
    gui_fonts_invisible(gui, 32.0f);
    gui_fonts_merge(gui, 32.0f, 28.0f);
    gui_fonts_fallbacks(gui, SYSFONT_WEIGHT_BOLD, 32.0f);

    gui->fonts.mono = gui_fonts_add(
        gui,
        jetbrainsmono_regular,
        17.0f,
        .OversampleH = 2,
        .OversampleV = 2);
    gui_fonts_invisible(gui, 17.0f);
    gui_fonts_fallbacks(gui, SYSFONT_WEIGHT_REGULAR, 17.0f);

    PLAT_LOG_T(PFX, "Loaded fonts");
}

void gui_fonts_free(gui_t* gui) {
    // The atlas reads the fallbacks' mapped data until it's cleared
    ImFontAtlas_Clear(gui->io->Fonts);
    sysfont_fallbacks_free(&gui->fonts.fallbacks);
}
