#include "sysfont.h"
#include "_sysfont.h"

#include <ctype.h>

// Codepoints only fonts for that language have, so a font for another language doesn't pass for it
static const sysfont_query_t sysfont_cjk_queries[_SYSFONT_CJK_COUNT] = {
    [SYSFONT_CJK_JA] = {.lang = "ja", .codepoint = 0x3042}, // Hiragana a
    [SYSFONT_CJK_ZH_CN] = {.lang = "zh-cn", .codepoint = 0x4eec}, // Simplified men
    [SYSFONT_CJK_ZH_TW] = {.lang = "zh-tw", .codepoint = 0x5011}, // Traditional men
    [SYSFONT_CJK_ZH_HK] = {.lang = "zh-hk", .codepoint = 0x5011}, // Traditional men
    [SYSFONT_CJK_KO] = {.lang = "ko", .codepoint = 0xd55c}, // Hangul han
};

static const sysfont_query_t sysfont_emoji_query = {
    .lang = "und-zsye",
    .codepoint = 0x1f600, // Grinning face
    .color = true,
};

// Returns _SYSFONT_CJK_COUNT for other languages
static sysfont_cjk_t sysfont_cjk_from_locale(const char* locale) {
    // Normalize "zh_TW.UTF-8@modifier" and "zh-Hant-TW" alike to lowercase with dashes
    char tag[32];
    size_t len = 0;
    for(; locale[len] != '\0' && locale[len] != '.' && locale[len] != '@'; len++) {
        if(len == sizeof(tag) - 1) break;
        tag[len] = locale[len] == '_' ? '-' : (char)tolower((unsigned char)locale[len]);
    }
    tag[len] = '\0';

    char* subtags = strchr(tag, '-');
    const size_t lang_len = subtags != NULL ? (size_t)(subtags - tag) : len;
    if(lang_len != 2) return _SYSFONT_CJK_COUNT;
    if(strncmp(tag, "ja", 2) == 0) return SYSFONT_CJK_JA;
    if(strncmp(tag, "ko", 2) == 0) return SYSFONT_CJK_KO;
    if(strncmp(tag, "zh", 2) != 0) return _SYSFONT_CJK_COUNT;
    if(subtags == NULL) return SYSFONT_CJK_ZH_CN;

    // Region decides over script, zh-Hant-HK is Hong Kong
    bool hant = false;
    for(char *save = NULL, *subtag = strtok_r(subtags, "-", &save); subtag != NULL;
        subtag = strtok_r(NULL, "-", &save)) {
        if(strcmp(subtag, "hk") == 0 || strcmp(subtag, "mo") == 0) return SYSFONT_CJK_ZH_HK;
        if(strcmp(subtag, "tw") == 0) return SYSFONT_CJK_ZH_TW;
        if(strcmp(subtag, "cn") == 0 || strcmp(subtag, "sg") == 0) return SYSFONT_CJK_ZH_CN;
        if(strcmp(subtag, "hant") == 0) hant = true;
    }
    return hant ? SYSFONT_CJK_ZH_TW : SYSFONT_CJK_ZH_CN;
}

void sysfont_cjk_order(m_string_list_t locales, sysfont_cjk_t order[_SYSFONT_CJK_COUNT]) {
    bool added[_SYSFONT_CJK_COUNT] = {0};
    size_t count = 0;
    for each(m_string_t*, locale, m_string_list_t, locales) {
        sysfont_cjk_t cjk = sysfont_cjk_from_locale(m_string_get_cstr(*locale));
        if(cjk == _SYSFONT_CJK_COUNT || added[cjk]) continue;
        added[cjk] = true;
        order[count++] = cjk;
    }
    // Most games with CJK text on F95zone are Japanese
    for(sysfont_cjk_t cjk = 0; cjk < _SYSFONT_CJK_COUNT; cjk++) {
        if(added[cjk]) continue;
        order[count++] = cjk;
    }
}

static void sysfont_clear(sysfont_t* font) {
    if(font->path != NULL) plat_path_free(font->path);
    plat_path_unmap(font->data, font->size);
    *font = (sysfont_t){0};
}

static void sysfont_find(
    sysfont_os_t* os,
    sysfont_query_t query,
    sysfont_weight_t weight,
    sysfont_t* fonts,
    size_t* count) {
    // Color fonts would get emboldened too, they rarely have weights
    query.weight = query.color ? SYSFONT_WEIGHT_REGULAR : weight;
    sysfont_t font = {0};
    if(!sysfont_os_find(os, &query, &font)) {
        PLAT_LOG_D(PFX, "No font for %s", query.lang);
        return;
    }

    // One font often covers several languages, like Noto Sans CJK, or a collection for each
    for(size_t i = 0; i < *count; i++) {
        if(fonts[i].index == font.index &&
           strcmp(plat_path_cstr(fonts[i].path), plat_path_cstr(font.path)) == 0) {
            sysfont_clear(&font);
            return;
        }
    }

    font.data = plat_path_map(font.path, &font.size);
    if(font.data == NULL) {
        sysfont_clear(&font);
        return;
    }
    PLAT_LOG_D(
        PFX,
        "Fallback for %s %s: %s#%" PRIi32 "%s%s",
        query.lang,
        weight == SYSFONT_WEIGHT_BOLD ? "bold" : "regular",
        plat_path_cstr(font.path),
        font.index,
        font.color ? " color" : "",
        font.embolden ? " embolden" : "");
    plat_assert(*count < SYSFONT_FALLBACKS_MAX);
    fonts[(*count)++] = font;
}

void sysfont_fallbacks_init(sysfont_fallbacks_t* fallbacks) {
    *fallbacks = (sysfont_fallbacks_t){0};
    sysfont_os_t* os = sysfont_os_init();
    if(os == NULL) {
        PLAT_LOG_W(PFX, "Can't look up system fonts, CJK and emoji may not display");
        return;
    }

    m_string_list_t locales;
    m_string_list_init(locales);
    sysfont_os_locales(locales);
    sysfont_cjk_t order[_SYSFONT_CJK_COUNT];
    sysfont_cjk_order(locales, order);
    m_string_list_clear(locales);

    for(sysfont_weight_t weight = 0; weight < _SYSFONT_WEIGHT_COUNT; weight++) {
        sysfont_t* fonts = fallbacks->fonts[weight];
        size_t* count = &fallbacks->count[weight];
        for(size_t i = 0; i < ARRAY_LEN(order); i++) {
            sysfont_find(os, sysfont_cjk_queries[order[i]], weight, fonts, count);
        }
        sysfont_find(os, sysfont_emoji_query, weight, fonts, count);
    }

    sysfont_os_free(os);
}

void sysfont_fallbacks_free(sysfont_fallbacks_t* fallbacks) {
    for(sysfont_weight_t weight = 0; weight < _SYSFONT_WEIGHT_COUNT; weight++) {
        for(size_t i = 0; i < fallbacks->count[weight]; i++) {
            sysfont_clear(&fallbacks->fonts[weight][i]);
        }
    }
    *fallbacks = (sysfont_fallbacks_t){0};
}
