// For nftw()
#define _GNU_SOURCE
#include <ftw.h>

#include "test.h"

#include <argtable3.h>
#include <plat/_plat_app.h>

#define PFX "Tests"

static test_t* tests_head = NULL;
static test_t** tests_tail = &tests_head;
static bool test_failed;

void test_register(test_t* test) {
    *tests_tail = test;
    tests_tail = &test->next;
}

void test_fail(const char* file, int32_t line, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "%s:%d: ", file, line);
    vfprintf(stderr, fmt, args);
    fputc('\n', stderr);
    va_end(args);
    test_failed = true;
}

plat_path_t* test_temp_dir_init() {
    const char* tmp = getenv("TMPDIR");
    plat_path_t* dir = plat_path_init(tmp != NULL && tmp[0] != '\0' ? tmp : "/tmp");
    plat_path_join(dir, PLAT_APP_NAME "-test-XXXXXX");
    char* path = strdup(plat_path_cstr(dir));
    plat_assert(mkdtemp(path) != NULL);
    plat_path_set(dir, path);
    free(path);
    return dir;
}

static int test_temp_dir_remove(const char* path, const struct stat* st, int flag, struct FTW* ftw) {
    UNUSED(st);
    UNUSED(flag);
    UNUSED(ftw);
    return remove(path);
}

void test_temp_dir_free(plat_path_t* dir) {
    nftw(plat_path_cstr(dir), test_temp_dir_remove, 16, FTW_DEPTH | FTW_PHYS);
    plat_path_free(dir);
}

// Filters are either a suite name or suite.test
static bool test_matches(test_t* test, struct arg_str* filters) {
    if(filters->count == 0) return true;
    for(int32_t i = 0; i < filters->count; i++) {
        const char* filter = filters->sval[i];
        const size_t suite_len = strlen(test->suite);
        if(strncmp(filter, test->suite, suite_len) != 0) continue;
        if(filter[suite_len] == '\0') return true;
        if(filter[suite_len] == '.' && strcmp(&filter[suite_len + 1], test->name) == 0)
            return true;
    }
    return false;
}

int main(int argc, char** argv) {
    struct arg_lit* help = arg_lit0("h", "help", "show this help and exit");
    struct arg_lit* list = arg_lit0("l", "list", "list tests and exit");
    struct arg_lit* verbose = arg_lit0("v", "verbose", "show trace logs");
    struct arg_str* filters = arg_strn(NULL, NULL, "<suite>[.<test>]", 0, 100, "tests to run");
    struct arg_end* end = arg_end(10);
    void* argtable[] = {help, list, verbose, filters, end};
    plat_assert(arg_nullcheck(argtable) == 0);

    const int32_t errors = arg_parse(argc, argv, argtable);
    if(help->count > 0 || errors > 0) {
        FILE* stream = errors > 0 ? stderr : stdout;
        if(errors > 0) {
            arg_print_errors(stream, end, argv[0]);
        }
        fprintf(stream, "Usage: %s", argv[0]);
        arg_print_syntax(stream, argtable, "\n");
        arg_print_glossary(stream, argtable, "  %-25s %s\n");
        arg_freetable(argtable, ARRAY_LEN(argtable));
        return errors > 0 ? 2 : 0;
    }

    // Keep output in order with logs and visible up to a crash
    setvbuf(stdout, NULL, _IOLBF, 0);
    plat_init();
    plat_log_set_level(verbose->count > 0 ? PLAT_LOG_LEVEL_TRACE : PLAT_LOG_LEVEL_WARN);

    size_t passed = 0;
    size_t failed = 0;
    for(test_t* test = tests_head; test != NULL; test = test->next) {
        if(!test_matches(test, filters)) continue;
        if(list->count > 0) {
            printf("%s.%s\n", test->suite, test->name);
            continue;
        }

        test_failed = false;
        test->func();
        if(test_failed) {
            printf("FAIL %s.%s\n", test->suite, test->name);
            failed++;
        } else {
            printf("ok   %s.%s\n", test->suite, test->name);
            passed++;
        }
    }

    if(list->count == 0) {
        printf("%zu passed, %zu failed\n", passed, failed);
        if(passed + failed == 0) {
            fprintf(stderr, "No tests matched\n");
            failed++;
        }
    }

    arg_freetable(argtable, ARRAY_LEN(argtable));
    return failed > 0 ? 1 : 0;
}
