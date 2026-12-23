#define TEST_SUITE "images_layout"
#include "test.h"

#include "images/format.h"
#include "images/layout.h"

static void layout_write(plat_path_t* dir, const char* name, const char* text) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    plat_path_t* parent = plat_path_dup(path);
    plat_path_parent(parent);
    plat_path_mkdir(parent, true);
    plat_path_write_raw(path, text, strlen(text));
    plat_path_free(parent);
    plat_path_free(path);
}

// Contents of the file, empty if missing
static const char* layout_read(plat_path_t* dir, const char* name) {
    static char text[64];
    text[0] = '\0';
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    m_string_t str;
    m_string_init(str);
    if(plat_path_read_text(path, str)) {
        snprintf(text, sizeof(text), "%s", m_string_get_cstr(str));
    }
    m_string_clear(str);
    plat_path_free(path);
    return text;
}

static bool layout_exists(plat_path_t* dir, const char* name) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    const bool exists = plat_path_is_file(path) || plat_path_is_dir(path);
    plat_path_free(path);
    return exists;
}

TEST(migrate) {
    plat_path_t* dir = test_temp_dir_init();
    layout_write(dir, "12.png", "cover 12");
    layout_write(dir, "12.bc7.ktx.zst", "cache 12");
    layout_write(dir, "-3.gif", "custom cover");
    layout_write(dir, "7.img", "unknown format");
    // Python's compress replace left only the cache
    layout_write(dir, "5.astc.ktx.zst", "only copy");
    // Already in the new layout, Python wrote a newer one since
    layout_write(dir, "8.webp", "new cover 8");
    layout_write(dir, "8/8.jpeg", "old cover 8");
    layout_write(dir, "8/8.bc7.ktx2", "old cache 8");
    layout_write(dir, "previews/12/abc.png", "preview");
    layout_write(dir, "notes.txt", "not a cover");
    layout_write(dir, "12abc.png", "not a cover");

    const size_t moved = images_migrate(dir);
    const size_t again = images_migrate(dir);

    CHECK_INT(moved, 4);
    CHECK_INT(again, 0);
    CHECK_STR(layout_read(dir, "12/12.png"), "cover 12");
    CHECK(!layout_exists(dir, "12.png"));
    CHECK(!layout_exists(dir, "12.bc7.ktx.zst"));
    CHECK_STR(layout_read(dir, "-3/-3.gif"), "custom cover");
    CHECK_STR(layout_read(dir, "7/7.img"), "unknown format");
    CHECK_STR(layout_read(dir, "5.astc.ktx.zst"), "only copy");
    CHECK(!layout_exists(dir, "5"));
    CHECK_STR(layout_read(dir, "8/8.webp"), "new cover 8");
    CHECK(!layout_exists(dir, "8/8.jpeg"));
    CHECK(!layout_exists(dir, "8/8.bc7.ktx2"));
    CHECK_STR(layout_read(dir, "previews/12/abc.png"), "preview");
    CHECK(layout_exists(dir, "notes.txt"));
    CHECK(layout_exists(dir, "12abc.png"));
    test_temp_dir_free(dir);
}

TEST(game_move) {
    plat_path_t* dir = test_temp_dir_init();
    layout_write(dir, "12/12.png", "cover");
    layout_write(dir, "12/12.bc7.ktx2", "cache");
    layout_write(dir, "previews/12/abc.png", "preview");
    // Left by a removed game
    layout_write(dir, "-1/-1.gif", "stale");

    images_game_move(dir, 12, -1);

    CHECK(!layout_exists(dir, "12"));
    CHECK(!layout_exists(dir, "previews/12"));
    CHECK_STR(layout_read(dir, "-1/-1.png"), "cover");
    CHECK_STR(layout_read(dir, "-1/-1.bc7.ktx2"), "cache");
    CHECK(!layout_exists(dir, "-1/-1.gif"));
    CHECK_STR(layout_read(dir, "previews/-1/abc.png"), "preview");
    test_temp_dir_free(dir);
}

TEST(game_delete) {
    plat_path_t* dir = test_temp_dir_init();
    layout_write(dir, "4/4.png", "cover");
    layout_write(dir, "previews/4/abc.png", "preview");
    layout_write(dir, "5/5.png", "other");

    images_game_delete(dir, 4, true);
    const bool cover_gone = !layout_exists(dir, "4");
    const bool previews_kept = layout_exists(dir, "previews/4/abc.png");
    images_game_delete(dir, 4, false);

    CHECK(cover_gone);
    CHECK(previews_kept);
    CHECK(!layout_exists(dir, "previews/4"));
    CHECK(layout_exists(dir, "5/5.png"));
    test_temp_dir_free(dir);
}

TEST(format_ext) {
    CHECK_STR(images_format_ext("\x89PNG\r\n\x1A\n....", 12), "png");
    CHECK_STR(images_format_ext("\xFF\xD8\xFF\xE0", 4), "jpeg");
    CHECK_STR(images_format_ext("GIF89a..", 8), "gif");
    CHECK_STR(images_format_ext("RIFF\0\0\0\0WEBPVP8 ", 16), "webp");
    CHECK_STR(
        images_format_ext(
            "\0\0\0\x1C"
            "ftypavif",
            12),
        "avif");
    CHECK_STR(
        images_format_ext(
            "\0\0\0\x1C"
            "ftypheic",
            12),
        "img");
    CHECK_STR(images_format_ext("BM......", 8), "bmp");
    CHECK_STR(images_format_ext("<html>", 6), "img");
    CHECK_STR(images_format_ext("\x89PNG", 4), "img");
    CHECK_STR(images_format_ext("", 0), "img");
}

TEST(scan) {
    plat_path_t* dir = test_temp_dir_init();
    layout_write(dir, "12/12.png", "cover");
    layout_write(dir, "12/12.bc7.ktx2", "cache");
    layout_write(dir, "-3/-3.jpeg", "cover");
    layout_write(dir, "-3/-3.gif", "animated");
    layout_write(dir, "4/4.astc.ktx2", "only a cache");
    layout_write(dir, "5/6.png", "wrong id");
    layout_write(dir, "previews/12/abc.png", "preview");
    layout_write(dir, "7.png", "not migrated");
    layout_write(dir, "8/8.bc7.ktx2.tmp", "compressing");

    images_covers_t covers;
    images_covers_init(covers);
    images_scan(dir, covers);
    const size_t count = images_covers_size(covers);
    const m_string_t* a = images_covers_get(covers, 12);
    const m_string_t* b = images_covers_get(covers, -3);
    const m_string_t* c = images_covers_get(covers, 4);
    CHECK_INT(count, 3);
    CHECK(a != NULL && m_string_equal_cstr_p(*a, "12.png"));
    CHECK(b != NULL && m_string_equal_cstr_p(*b, "-3.gif"));
    // Left by compress replace
    CHECK(c != NULL && m_string_equal_cstr_p(*c, "4.astc.ktx2"));
    images_covers_clear(covers);
    test_temp_dir_free(dir);
}

TEST(set_cover) {
    plat_path_t* dir = test_temp_dir_init();
    layout_write(dir, "9/9.png", "old");
    layout_write(dir, "9/9.bc7.ktx2", "old cache");
    m_string_t name;
    m_string_init(name);

    const bool written = images_set_cover(dir, 9, "GIF89a..", 8, name);
    CHECK(written);
    CHECK_STR(m_string_get_cstr(name), "9.gif");
    CHECK_STR(layout_read(dir, "9/9.gif"), "GIF89a..");
    CHECK(!layout_exists(dir, "9/9.png"));
    CHECK(!layout_exists(dir, "9/9.bc7.ktx2"));

    // Dead images remove it
    images_set_cover(dir, 9, NULL, 0, name);
    CHECK(m_string_empty_p(name));
    CHECK(!layout_exists(dir, "9"));

    m_string_clear(name);
    test_temp_dir_free(dir);
}

TEST(caches) {
    char name[48];
    images_cache_name(-3, TEX_COMPRESS_BC7, name, sizeof(name));
    CHECK_STR(name, "-3.bc7.ktx2");
    images_cache_name(12, TEX_COMPRESS_ASTC, name, sizeof(name));
    CHECK_STR(name, "12.astc.ktx2");
    CHECK(images_is_cache("12.astc.ktx2"));
    CHECK(!images_is_cache("12.png"));

    plat_path_t* dir = test_temp_dir_init();
    layout_write(dir, "12/12.png", "cover");
    layout_write(dir, "12/12.astc.ktx2", "other cache");
    layout_write(dir, "12/12.bc7.ktx2", "cache");
    images_keep_only(dir, 12, "12.bc7.ktx2");
    CHECK(!layout_exists(dir, "12/12.png"));
    CHECK(!layout_exists(dir, "12/12.astc.ktx2"));
    CHECK_STR(layout_read(dir, "12/12.bc7.ktx2"), "cache");
    test_temp_dir_free(dir);
}
