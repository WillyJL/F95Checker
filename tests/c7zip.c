#define TEST_SUITE "c7zip"
#include "test.h"

#include <c7zip/c7zip.h>
#include <sys/stat.h>
#include <unistd.h>

#include "archives.h"

static plat_path_t* write_in(plat_path_t* dir, const char* name, const void* data, size_t size) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    plat_path_write_raw(path, data, size);
    return path;
}

TEST(extract) {
    plat_path_t* dir = test_temp_dir_init();
    // Not only ASCII
    plat_path_t* zip = write_in(dir, "gäme.zip", test_zip, sizeof(test_zip));
    plat_path_t* out = plat_path_dup(dir);
    plat_path_join(out, "öut");
    m_string_t error;
    m_string_init(error);
    CHECK(c7zip_extract(plat_path_cstr(zip), plat_path_cstr(out), NULL, NULL, error));
    plat_path_join(out, "game/readme.txt");
    m_string_t text;
    m_string_init(text);
    CHECK(plat_path_read_text(out, text));
    CHECK_MSTR(text, "hello zip");
    m_string_clear(text);
    m_string_clear(error);
    plat_path_free(zip);
    plat_path_free(out);
    test_temp_dir_free(dir);
}

TEST(extract_errors) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* junk = write_in(dir, "junk.zip", "junk", 4);
    // Cut off in the middle of the file data
    plat_path_t* cut = write_in(dir, "cut.zip", test_zip, 40);
    plat_path_t* out = plat_path_dup(dir);
    plat_path_join(out, "out");
    m_string_t error;
    m_string_init(error);
    CHECK(!c7zip_extract(plat_path_cstr(junk), plat_path_cstr(out), NULL, NULL, error));
    CHECK_MSTR(error, "Can not open the file as archive");
    m_string_reset(error);
    CHECK(!c7zip_extract(plat_path_cstr(cut), plat_path_cstr(out), NULL, NULL, error));
    CHECK(!m_string_empty_p(error));
    m_string_clear(error);
    plat_path_free(junk);
    plat_path_free(cut);
    plat_path_free(out);
    test_temp_dir_free(dir);
}

// Like Python's own zip extraction: modes and symlinks are kept, nothing ends up outside
TEST(extract_unix) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* zip = write_in(dir, "unix.zip", test_zip_unix, sizeof(test_zip_unix));
    plat_path_t* out = plat_path_dup(dir);
    plat_path_join(out, "a/b/out");
    m_string_t error, path;
    m_string_init(error);
    m_string_init(path);
    // Unlike Python, the dangerous link is reported
    CHECK(!c7zip_extract(plat_path_cstr(zip), plat_path_cstr(out), NULL, NULL, error));

    struct stat info;
    m_string_printf(path, "%s/game/run.sh", plat_path_cstr(out));
    CHECK_INT(stat(m_string_get_cstr(path), &info), 0);
    CHECK_INT(info.st_mode & 0777, 0755);
    m_string_printf(path, "%s/game/link", plat_path_cstr(out));
    CHECK_INT(lstat(m_string_get_cstr(path), &info), 0);
    CHECK(S_ISLNK(info.st_mode));
    char target[64] = "";
    CHECK(readlink(m_string_get_cstr(path), target, sizeof(target) - 1) > 0);
    CHECK_STR(target, "data.txt");
    m_string_printf(path, "%s/game/evil_link", plat_path_cstr(out));
    CHECK(lstat(m_string_get_cstr(path), &info) != 0 || !S_ISLNK(info.st_mode));
    m_string_printf(path, "%s/escape.txt", plat_path_cstr(out));
    CHECK_INT(stat(m_string_get_cstr(path), &info), 0);
    m_string_printf(path, "%s/a/b/escape.txt", plat_path_cstr(dir));
    CHECK(stat(m_string_get_cstr(path), &info) != 0);

    m_string_clear(error);
    m_string_clear(path);
    plat_path_free(zip);
    plat_path_free(out);
    test_temp_dir_free(dir);
}
