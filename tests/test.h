#pragma once

#include <math.h>
#include <plat/plat.h>

// Each test file defines TEST_SUITE before including this, tests are registered at startup
typedef struct test_t {
    const char* suite;
    const char* name;
    void (*func)();
    struct test_t* next;
} test_t;

void test_register(test_t* test);
void test_fail(const char* file, int32_t line, const char* fmt, ...) PLAT_PRINTF(3);

#define TEST(test_name)                                              \
    static void test_##test_name();                                  \
    static test_t test_##test_name##_info = {                        \
        .suite = TEST_SUITE,                                         \
        .name = #test_name,                                          \
        .func = test_##test_name};                                   \
    [[gnu::constructor]] static void test_##test_name##_register() { \
        test_register(&test_##test_name##_info);                     \
    }                                                                \
    static void test_##test_name()

// Checks return from the test on failure, so they can only be used directly in test bodies
#define CHECK(cond)                                     \
    do {                                                \
        if(!(cond)) {                                   \
            test_fail(__FILE__, __LINE__, "%s", #cond); \
            return;                                     \
        }                                               \
    } while(0)

#define CHECK_INT(actual, expected)             \
    do {                                        \
        const long long _actual = (actual);     \
        const long long _expected = (expected); \
        if(_actual != _expected) {              \
            test_fail(                          \
                __FILE__,                       \
                __LINE__,                       \
                "%s == %lld, expected %lld",    \
                #actual,                        \
                _actual,                        \
                _expected);                     \
            return;                             \
        }                                       \
    } while(0)

#define CHECK_FLOAT(actual, expected)                                                            \
    do {                                                                                         \
        const double _actual = (actual);                                                         \
        const double _expected = (expected);                                                     \
        if(fabs(_actual - _expected) > 1e-6) {                                                   \
            test_fail(__FILE__, __LINE__, "%s == %g, expected %g", #actual, _actual, _expected); \
            return;                                                                              \
        }                                                                                        \
    } while(0)

#define CHECK_STR(actual, expected)                              \
    do {                                                         \
        const char* _actual = (actual);                          \
        const char* _expected = (expected);                      \
        if(_actual == NULL || strcmp(_actual, _expected) != 0) { \
            test_fail(                                           \
                __FILE__,                                        \
                __LINE__,                                        \
                "%s == \"%s\", expected \"%s\"",                 \
                #actual,                                         \
                _actual,                                         \
                _expected);                                      \
            return;                                              \
        }                                                        \
    } while(0)

#define CHECK_MSTR(actual, expected) CHECK_STR(m_string_get_cstr(actual), expected)

// Fresh empty directory, removed with its contents on free
plat_path_t* test_temp_dir_init();
void test_temp_dir_free(plat_path_t* dir);
