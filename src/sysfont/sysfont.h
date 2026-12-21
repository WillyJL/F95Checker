#pragma once

#include <plat/plat.h>

// Fonts installed on the system, used as fallbacks for what the bundled fonts don't cover

// ImGui fonts have at most 16 sources (ImFontGlyph.SourceIdx), the bundled fonts use up to 4
#define SYSFONT_FALLBACKS_MAX (8)

// Han characters are shared between these but drawn differently per language, so they are ordered
// by the user's languages
typedef enum : uint8_t {
    SYSFONT_CJK_JA,
    SYSFONT_CJK_ZH_CN,
    SYSFONT_CJK_ZH_TW,
    SYSFONT_CJK_ZH_HK,
    SYSFONT_CJK_KO,
    _SYSFONT_CJK_COUNT,
} sysfont_cjk_t;

typedef enum : uint8_t {
    SYSFONT_WEIGHT_REGULAR,
    SYSFONT_WEIGHT_BOLD,
    _SYSFONT_WEIGHT_COUNT,
} sysfont_weight_t;

typedef struct {
    plat_path_t* path;
    // Face in a collection, with the named instance of variable fonts in the upper 16 bits like
    // FreeType expects
    int32_t index;
    // Has color glyphs, like emoji
    bool color;
    // Lighter than the requested weight, should be emboldened
    bool embolden;
    const void* data;
    size_t size;
} sysfont_t;

typedef struct {
    sysfont_t fonts[_SYSFONT_WEIGHT_COUNT][SYSFONT_FALLBACKS_MAX];
    size_t count[_SYSFONT_WEIGHT_COUNT];
} sysfont_fallbacks_t;

// Finds and maps fallback fonts for each weight, in order of preference: CJK by the user's
// languages, then emoji. Fonts that are missing, or no way to find them, leave fewer or none.
void sysfont_fallbacks_init(sysfont_fallbacks_t* fallbacks);
void sysfont_fallbacks_free(sysfont_fallbacks_t* fallbacks);

// Order of CJK languages for the user's locales (most preferred first, POSIX or BCP 47 names).
// CJK languages the user has come first in the same order, the rest keep the default order.
void sysfont_cjk_order(m_string_list_t locales, sysfont_cjk_t order[_SYSFONT_CJK_COUNT]);
