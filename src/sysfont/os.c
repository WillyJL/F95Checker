#include "_sysfont.h"

#if PLAT_OS == PLAT_OS_WINDOWS

#error Not implemented // FIXME: system fonts on windows, IDWriteFontFallback::MapCharacters()

#elif PLAT_OS == PLAT_OS_LINUX

#include <SDL3/SDL_loadso.h>

// Loaded at runtime so the app still starts without it. Only the few types and functions used
// here are declared, their ABI has been stable since fontconfig 2.x.
typedef int FcBool;
typedef unsigned char FcChar8;
typedef unsigned int FcChar32;
typedef struct _FcConfig FcConfig;
typedef struct _FcPattern FcPattern;
typedef struct _FcCharSet FcCharSet;
typedef enum {
    FcResultMatch,
} FcResult;
typedef enum {
    FcMatchPattern,
} FcMatchKind;
#define FcTrue           (1)
#define FC_WEIGHT_NORMAL (80)
#define FC_WEIGHT_BOLD   (200)

#define SYSFONT_FC_FUNCTIONS(X)                                                         \
    X(FcConfig*, FcInitLoadConfigAndFonts, (void))                                      \
    X(void, FcConfigDestroy, (FcConfig*))                                               \
    X(FcPattern*, FcPatternCreate, (void))                                              \
    X(void, FcPatternDestroy, (FcPattern*))                                             \
    X(FcBool, FcPatternAddString, (FcPattern*, const char*, const FcChar8*))            \
    X(FcBool, FcPatternAddInteger, (FcPattern*, const char*, int))                      \
    X(FcBool, FcPatternAddBool, (FcPattern*, const char*, FcBool))                      \
    X(FcBool, FcConfigSubstitute, (FcConfig*, FcPattern*, FcMatchKind))                 \
    X(void, FcDefaultSubstitute, (FcPattern*))                                          \
    X(FcPattern*, FcFontMatch, (FcConfig*, FcPattern*, FcResult*))                      \
    X(FcResult, FcPatternGetString, (const FcPattern*, const char*, int, FcChar8**))    \
    X(FcResult, FcPatternGetInteger, (const FcPattern*, const char*, int, int*))        \
    X(FcResult, FcPatternGetBool, (const FcPattern*, const char*, int, FcBool*))        \
    X(FcResult, FcPatternGetCharSet, (const FcPattern*, const char*, int, FcCharSet**)) \
    X(FcBool, FcCharSetHasChar, (const FcCharSet*, FcChar32))

struct sysfont_os_t {
    FcConfig* config;
#define X(ret, name, args) ret(*name) args;
    SYSFONT_FC_FUNCTIONS(X)
#undef X
};

sysfont_os_t* sysfont_os_init(void) {
    SDL_SharedObject* lib = SDL_LoadObject("libfontconfig.so.1");
    if(lib == NULL) {
        PLAT_LOG_W(PFX, "Can't load fontconfig: %s", SDL_GetError());
        return NULL;
    }
    sysfont_os_t* os = calloc(1, sizeof(sysfont_os_t));
#define X(ret, name, args)                                            \
    os->name = (ret(*) args)SDL_LoadFunction(lib, #name);             \
    if(os->name == NULL) {                                            \
        PLAT_LOG_W(PFX, "Can't load fontconfig: %s", SDL_GetError()); \
        sysfont_os_free(os);                                          \
        return NULL;                                                  \
    }
    SYSFONT_FC_FUNCTIONS(X)
#undef X

    // Own config instead of the global one, other libraries in the process may use that
    os->config = os->FcInitLoadConfigAndFonts();
    if(os->config == NULL) {
        PLAT_LOG_W(PFX, "Can't load fontconfig config");
        sysfont_os_free(os);
        return NULL;
    }
    return os;
}

void sysfont_os_free(sysfont_os_t* os) {
    if(os->config != NULL) os->FcConfigDestroy(os->config);
    // Never unloaded, fontconfig keeps process wide caches that only FcFini() frees, which isn't
    // safe while other libraries in the process may use it
    free(os);
}

bool sysfont_os_find(sysfont_os_t* os, const sysfont_query_t* query, sysfont_t* font) {
    FcPattern* pattern = os->FcPatternCreate();
    if(pattern == NULL) return false;
    // Generic families let the user's config pick, like other apps do
    os->FcPatternAddString(
        pattern,
        "family",
        (const FcChar8*)(query->color ? "emoji" : "sans-serif"));
    os->FcPatternAddString(pattern, "lang", (const FcChar8*)query->lang);
    os->FcPatternAddInteger(
        pattern,
        "weight",
        query->weight == SYSFONT_WEIGHT_BOLD ? FC_WEIGHT_BOLD : FC_WEIGHT_NORMAL);
    if(query->color) {
        os->FcPatternAddBool(pattern, "color", FcTrue);
    }
    os->FcConfigSubstitute(os->config, pattern, FcMatchPattern);
    os->FcDefaultSubstitute(pattern);

    FcResult result;
    FcPattern* match = os->FcFontMatch(os->config, pattern, &result);
    os->FcPatternDestroy(pattern);
    if(match == NULL) return false;

    bool found = false;
    FcChar8* file = NULL;
    int index = 0;
    FcCharSet* charset = NULL;
    FcBool color = 0;
    FcBool embolden = 0;
    // Matching never fails, it falls back to any font, so check that it covers the language
    if(os->FcPatternGetString(match, "file", 0, &file) == FcResultMatch &&
       os->FcPatternGetCharSet(match, "charset", 0, &charset) == FcResultMatch &&
       os->FcCharSetHasChar(charset, query->codepoint)) {
        os->FcPatternGetInteger(match, "index", 0, &index);
        os->FcPatternGetBool(match, "color", 0, &color);
        os->FcPatternGetBool(match, "embolden", 0, &embolden);
        FcChar8* family = NULL;
        os->FcPatternGetString(match, "family", 0, &family);
        PLAT_LOG_T(
            PFX,
            "Matched %s for %s",
            family != NULL ? (const char*)family : "?",
            query->lang);
        font->path = plat_path_init((const char*)file);
        font->index = index;
        font->color = color;
        font->embolden = embolden;
        found = true;
    }
    os->FcPatternDestroy(match);
    return found;
}

void sysfont_os_locales(m_string_list_t locales) {
    // Same precedence as gettext, LANGUAGE is a list and only applies when a locale is set
    const char* locale = NULL;
    const char* vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for(size_t i = 0; i < ARRAY_LEN(vars) && locale == NULL; i++) {
        const char* value = getenv(vars[i]);
        if(value != NULL && value[0] != '\0') locale = value;
    }
    if(locale == NULL || strcmp(locale, "C") == 0 || strcmp(locale, "POSIX") == 0) return;

    const char* language = getenv("LANGUAGE");
    if(language != NULL) {
        char* list = strdup(language);
        char* save = NULL;
        for(char* lang = strtok_r(list, ":", &save); lang != NULL;
            lang = strtok_r(NULL, ":", &save)) {
            m_string_set(*m_string_list_push_back_new(locales), lang);
        }
        free(list);
    }
    m_string_set(*m_string_list_push_back_new(locales), locale);
}

#elif PLAT_OS == PLAT_OS_MACOS

#error Not implemented // FIXME: system fonts on macos, CTFontCreateForString()

#endif
