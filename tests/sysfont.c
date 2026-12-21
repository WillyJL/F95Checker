#define TEST_SUITE "sysfont"
#include "test.h"

#include "sysfont/_sysfont.h"

static void sysfont_test_order(const char* const* locales, size_t count, sysfont_cjk_t order[]) {
    m_string_list_t list;
    m_string_list_init(list);
    for(size_t i = 0; i < count; i++) {
        m_string_set(*m_string_list_push_back_new(list), locales[i]);
    }
    sysfont_cjk_order(list, order);
    m_string_list_clear(list);
}

#define CHECK_ORDER(locales, ...)                                \
    do {                                                         \
        const sysfont_cjk_t _order_expected[] = {__VA_ARGS__};   \
        sysfont_cjk_t _order[_SYSFONT_CJK_COUNT];                \
        sysfont_test_order(locales, ARRAY_LEN(locales), _order); \
        for(size_t _i = 0; _i < _SYSFONT_CJK_COUNT; _i++) {      \
            CHECK_INT(_order[_i], _order_expected[_i]);          \
        }                                                        \
    } while(0)

TEST(cjk_order_default) {
    const char* locales[] = {"en_US.UTF-8", "C", "jbo", "kok", "zhx"};
    CHECK_ORDER(
        locales,
        SYSFONT_CJK_JA,
        SYSFONT_CJK_ZH_CN,
        SYSFONT_CJK_ZH_TW,
        SYSFONT_CJK_ZH_HK,
        SYSFONT_CJK_KO);
}

TEST(cjk_order_user_first) {
    const char* locales[] = {"zh_TW.UTF-8"};
    CHECK_ORDER(
        locales,
        SYSFONT_CJK_ZH_TW,
        SYSFONT_CJK_JA,
        SYSFONT_CJK_ZH_CN,
        SYSFONT_CJK_ZH_HK,
        SYSFONT_CJK_KO);
}

TEST(cjk_order_several) {
    const char* locales[] = {"de", "ko-KR", "zh-Hant-HK", "ja_JP.UTF-8@modifier", "ko"};
    CHECK_ORDER(
        locales,
        SYSFONT_CJK_KO,
        SYSFONT_CJK_ZH_HK,
        SYSFONT_CJK_JA,
        SYSFONT_CJK_ZH_CN,
        SYSFONT_CJK_ZH_TW);
}

TEST(cjk_order_chinese_variants) {
    const struct {
        const char* locale;
        sysfont_cjk_t cjk;
    } cases[] = {
        {"zh", SYSFONT_CJK_ZH_CN},
        {"zh_CN.GB2312", SYSFONT_CJK_ZH_CN},
        {"zh_SG", SYSFONT_CJK_ZH_CN},
        {"zh-Hans", SYSFONT_CJK_ZH_CN},
        {"zh-Hant", SYSFONT_CJK_ZH_TW},
        {"zh-Hant-CN", SYSFONT_CJK_ZH_CN},
        {"zh_TW", SYSFONT_CJK_ZH_TW},
        {"zh_HK.UTF-8", SYSFONT_CJK_ZH_HK},
        {"zh-MO", SYSFONT_CJK_ZH_HK},
    };
    for(size_t i = 0; i < ARRAY_LEN(cases); i++) {
        sysfont_cjk_t order[_SYSFONT_CJK_COUNT];
        sysfont_test_order(&cases[i].locale, 1, order);
        if(order[0] != cases[i].cjk) {
            test_fail(__FILE__, __LINE__, "%s: %d != %d", cases[i].locale, order[0], cases[i].cjk);
            return;
        }
    }
}

#if PLAT_OS == PLAT_OS_LINUX

static void sysfont_test_locales(m_string_t joined) {
    m_string_list_t locales;
    m_string_list_init(locales);
    sysfont_os_locales(locales);
    m_string_reset(joined);
    for each(m_string_t*, locale, m_string_list_t, locales) {
        if(!m_string_empty_p(joined)) m_string_push_back(joined, ',');
        m_string_cat(joined, *locale);
    }
    m_string_list_clear(locales);
}

TEST(os_locales) {
    const char* vars[] = {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"};
    char* saved[ARRAY_LEN(vars)];
    for(size_t i = 0; i < ARRAY_LEN(vars); i++) {
        const char* value = getenv(vars[i]);
        saved[i] = value != NULL ? strdup(value) : NULL;
        unsetenv(vars[i]);
    }

    m_string_t language, c, all;
    m_string_init(language);
    m_string_init(c);
    m_string_init(all);
    setenv("LANGUAGE", "ko:ja_JP", 1);
    setenv("LANG", "en_US.UTF-8", 1);
    sysfont_test_locales(language);
    // LANGUAGE is ignored without a locale
    setenv("LANG", "C", 1);
    sysfont_test_locales(c);
    unsetenv("LANGUAGE");
    setenv("LC_ALL", "ja_JP.UTF-8", 1);
    sysfont_test_locales(all);

    for(size_t i = 0; i < ARRAY_LEN(vars); i++) {
        if(saved[i] != NULL) {
            setenv(vars[i], saved[i], 1);
            free(saved[i]);
        } else {
            unsetenv(vars[i]);
        }
    }

    CHECK_MSTR(language, "ko,ja_JP,en_US.UTF-8");
    CHECK_MSTR(c, "");
    CHECK_MSTR(all, "ja_JP.UTF-8");
    m_string_clear(language);
    m_string_clear(c);
    m_string_clear(all);
}

#endif
