#define TEST_SUITE "downloads"
#include "test.h"

#include <unistd.h>

#include "archives.h"
#include "downloads/downloads.h"
#include "downloads/speed.h"

static plat_path_t* write_in(plat_path_t* dir, const char* name, const void* data, size_t size) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    plat_path_write_raw(path, data, size);
    return path;
}

static bool read_in(plat_path_t* dir, const char* name, m_string_ptr out) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    const bool ok = plat_path_read_text(path, out);
    plat_path_free(path);
    return ok;
}

static bool exists_in(plat_path_t* dir, const char* name) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    const bool exists = plat_path_is_file(path) || plat_path_is_dir(path);
    plat_path_free(path);
    return exists;
}

static bool cancel_always(void* ctx, uint64_t progress, uint64_t total) {
    UNUSED(ctx);
    UNUSED(progress);
    UNUSED(total);
    return true;
}

typedef struct {
    int32_t calls;
    uint64_t progress;
    uint64_t total;
    bool backwards;
} progress_t;

static bool progress_record(void* ctx, uint64_t progress, uint64_t total) {
    progress_t* p = ctx;
    p->backwards |= p->calls > 0 && progress < p->progress && total == p->total;
    p->calls++;
    p->progress = progress;
    p->total = total;
    return false;
}

TEST(speed) {
    downloads_speed_t speed;
    downloads_speed_reset(&speed, 100.0, 0);
    const float64_t none = downloads_speed_get(&speed, 100.0);

    // 1000 B/s for 10s, then 100 B/s, with updates more often than samples are kept
    int64_t position = 0;
    float64_t now = 100.0;
    for(int32_t i = 0; i < 100; i++) {
        now += 0.1;
        position += 100;
        downloads_speed_add(&speed, now, position);
    }
    const float64_t fast = downloads_speed_get(&speed, now);
    for(int32_t i = 0; i < 100; i++) {
        now += 0.1;
        position += 10;
        downloads_speed_add(&speed, now, position);
    }
    // Not the 550 B/s average of the whole download
    const float64_t slow = downloads_speed_get(&speed, now);

    // Falls while nothing arrives
    const float64_t stalled = downloads_speed_get(&speed, now + 60.0);

    // Shortly after starting it's over what there is
    downloads_speed_reset(&speed, 0.0, 0);
    downloads_speed_add(&speed, 0.5, 500);
    const float64_t starting = downloads_speed_get(&speed, 0.5);

    CHECK_FLOAT(none, 0.0);
    CHECK(fast > 950.0 && fast < 1050.0);
    CHECK(slow > 95.0 && slow < 110.0);
    CHECK(stalled < 10.0);
    CHECK(starting > 950.0 && starting < 1050.0);
}

TEST(size_format) {
    m_string_t out;
    m_string_init(out);
    // Outputs of Python's sizeof_fmt()
    const struct {
        float64_t num;
        bool whole;
        const char* expected;
    } cases[] = {
        {0, true, "0B"},
        {99, true, "99B"},
        {100, true, "100B"},
        {1023, true, "1023B"},
        {1024, true, "1.0KiB"},
        {1536, true, "1.5KiB"},
        {102400, true, "100KiB"},
        {11010048, true, "10.5MiB"},
        {3626777458843887524118528.0, true, "3.0YiB"},
        {241785163922925834941235200.0, true, "200YiB"},
        {5.0, false, "5.0B"},
        {99.96, false, "100.0B"},
        {2048.0, false, "2.0KiB"},
    };
    for(size_t i = 0; i < ARRAY_LEN(cases); i++) {
        downloads_size_format(cases[i].num, cases[i].whole, out);
        CHECK_MSTR(out, cases[i].expected);
    }
    m_string_clear(out);
}

TEST(archive_extension) {
    CHECK_STR(downloads_archive_extension("Game-1.0-pc.zip"), ".zip");
    CHECK_STR(downloads_archive_extension("Game.TAR.GZ"), ".tar.gz");
    CHECK_STR(downloads_archive_extension("game.tar"), ".tar");
    CHECK_STR(downloads_archive_extension("game.txz"), ".txz");
    CHECK_STR(downloads_archive_extension("game.7z"), ".7z");
    CHECK_STR(downloads_archive_extension("game.rar"), ".rar");
    CHECK(downloads_archive_extension("game.apk") == NULL);
    CHECK(downloads_archive_extension("zip") == NULL);
    CHECK(downloads_archive_extension("") == NULL);
}

TEST(file_name) {
    m_string_t out;
    m_string_init(out);
    CHECK(downloads_file_name("Game-1.0.zip", out));
    CHECK_MSTR(out, "Game-1.0.zip");
    CHECK(downloads_file_name("../../.bashrc", out));
    CHECK_MSTR(out, ".bashrc");
    CHECK(downloads_file_name("C:\\Windows\\game.exe", out));
    CHECK_MSTR(out, "game.exe");
    CHECK(!downloads_file_name("dir/..", out));
    CHECK(!downloads_file_name("dir/", out));
    CHECK(!downloads_file_name("", out));
    m_string_clear(out);
}

TEST(sha1) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = write_in(dir, "file", "hello", 5);
    m_string_t out, error;
    m_string_init(out);
    m_string_init(error);
    CHECK(downloads_sha1(path, NULL, NULL, out, error));
    CHECK_MSTR(out, "aaf4c61ddcc5e8a2dabede0f3b482cd9aea9434d");
    progress_t progress = {};
    CHECK(downloads_sha1(path, progress_record, &progress, out, error));
    CHECK_MSTR(out, "aaf4c61ddcc5e8a2dabede0f3b482cd9aea9434d");
    CHECK(progress.calls > 0);
    CHECK(!progress.backwards);
    CHECK_INT(progress.progress, 5);
    CHECK_INT(progress.total, 5);
    CHECK(!downloads_sha1(path, cancel_always, NULL, out, error));
    plat_path_set_name(path, "missing");
    CHECK(!downloads_sha1(path, NULL, NULL, out, error));
    CHECK(!m_string_empty_p(error));
    m_string_clear(out);
    m_string_clear(error);
    plat_path_free(path);
    test_temp_dir_free(dir);
}

TEST(extract) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* zip = write_in(dir, "game.zip", test_zip, sizeof(test_zip));
    plat_path_t* tar_gz = write_in(dir, "game.tar.gz", test_tar_gz, sizeof(test_tar_gz));
    plat_path_t* junk = write_in(dir, "junk.zip", "junk", 4);
    plat_path_t* out = plat_path_dup(dir);
    plat_path_join(out, "out");
    m_string_t text, error;
    m_string_init(text);
    m_string_init(error);

    progress_t progress = {};
    CHECK(downloads_extract(
        plat_path_cstr(zip),
        ".zip",
        plat_path_cstr(out),
        progress_record,
        &progress,
        error));
    CHECK(read_in(out, "game/readme.txt", text));
    CHECK_MSTR(text, "hello zip");
    CHECK(progress.calls > 0);
    CHECK(!progress.backwards);
    CHECK(progress.total > 0 && progress.progress == progress.total);

    // The contents of the tar, not the tar
    CHECK(downloads_extract(
        plat_path_cstr(tar_gz),
        ".tar.gz",
        plat_path_cstr(out),
        NULL,
        NULL,
        error));
    CHECK(read_in(out, "game/readme.txt", text));
    CHECK_MSTR(text, "hello tar");
    CHECK(!exists_in(out, ".F95Checker-tar"));

    CHECK(
        !downloads_extract(plat_path_cstr(junk), ".zip", plat_path_cstr(out), NULL, NULL, error));
    CHECK(!m_string_empty_p(error));

    m_string_clear(text);
    m_string_clear(error);
    plat_path_free(zip);
    plat_path_free(tar_gz);
    plat_path_free(junk);
    plat_path_free(out);
    test_temp_dir_free(dir);
}

TEST(extract_cancel) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* zip = write_in(dir, "game.zip", test_zip, sizeof(test_zip));
    plat_path_t* out = plat_path_dup(dir);
    plat_path_join(out, "out");
    m_string_t error;
    m_string_init(error);
    CHECK(!downloads_extract(
        plat_path_cstr(zip),
        ".zip",
        plat_path_cstr(out),
        cancel_always,
        NULL,
        error));
    m_string_clear(error);
    plat_path_free(zip);
    plat_path_free(out);
    test_temp_dir_free(dir);
}

TEST(delete) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* game_dir = plat_path_dup(dir);
    plat_path_join(game_dir, "Game");
    plat_path_mkdir(game_dir, true);
    plat_path_t* file = write_in(game_dir, "game.zip", "zip", 3);
    plat_path_t* extracted = plat_path_dup(game_dir);
    plat_path_join(extracted, "game");
    plat_path_t* inner = plat_path_dup(extracted);
    plat_path_join(inner, "sub");
    plat_path_mkdir(inner, true);
    plat_path_free(write_in(inner, "file", "x", 1));
    // Not followed into
    plat_path_t* outside = plat_path_dup(dir);
    plat_path_join(outside, "outside");
    plat_path_mkdir(outside, true);
    plat_path_free(write_in(outside, "keep", "x", 1));
    m_string_t link;
    m_string_init_printf(link, "%s/link", plat_path_cstr(inner));
    CHECK_INT(symlink(plat_path_cstr(outside), m_string_get_cstr(link)), 0);

    // The game dir isn't empty yet
    plat_path_free(write_in(game_dir, "other", "x", 1));
    downloads_delete(plat_path_cstr(file), plat_path_cstr(extracted), 1);
    CHECK(!plat_path_is_file(file));
    CHECK(!plat_path_is_dir(extracted));
    CHECK(plat_path_is_dir(game_dir));
    CHECK(exists_in(outside, "keep"));

    // Now it is, but its parent isn't removed past the nest level
    plat_path_t* other = plat_path_dup(game_dir);
    plat_path_join(other, "other");
    downloads_delete(plat_path_cstr(other), NULL, 1);
    CHECK(!plat_path_is_dir(game_dir));
    CHECK(plat_path_is_dir(dir));

    m_string_clear(link);
    plat_path_free(other);
    plat_path_free(game_dir);
    plat_path_free(file);
    plat_path_free(extracted);
    plat_path_free(inner);
    plat_path_free(outside);
    test_temp_dir_free(dir);
}
