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

    CHECK_INT(moved, 5);
    CHECK_INT(again, 0);
    CHECK_STR(layout_read(dir, "12/12.png"), "cover 12");
    CHECK(!layout_exists(dir, "12.png"));
    CHECK(!layout_exists(dir, "12.bc7.ktx.zst"));
    CHECK_STR(layout_read(dir, "-3/-3.gif"), "custom cover");
    CHECK_STR(layout_read(dir, "7/7.img"), "unknown format");
    // Moved too, to be converted by texture compression
    CHECK_STR(layout_read(dir, "5/5.astc.ktx.zst"), "only copy");
    CHECK(!layout_exists(dir, "5.astc.ktx.zst"));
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
    layout_write(dir, "9/9.bc7.ktx.zst", "only Python's cache");
    layout_write(dir, "10/10.bc7.ktx.zst", "Python's cache");
    layout_write(dir, "10/10.astc.ktx2", "converted");

    images_covers_t covers;
    images_covers_init(covers);
    images_scan(dir, covers);
    const size_t count = images_covers_size(covers);
    const m_string_t* a = images_covers_get(covers, 12);
    const m_string_t* b = images_covers_get(covers, -3);
    const m_string_t* c = images_covers_get(covers, 4);
    const m_string_t* d = images_covers_get(covers, 9);
    const m_string_t* e = images_covers_get(covers, 10);
    CHECK_INT(count, 5);
    CHECK(d != NULL && m_string_equal_cstr_p(*d, "9.bc7.ktx.zst"));
    CHECK(e != NULL && m_string_equal_cstr_p(*e, "10.astc.ktx2"));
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

TEST(preview_digest) {
    char digest[IMAGES_DIGEST_SIZE];
    // Same as Python's hashlib.sha1(url.encode("utf-8")).hexdigest()
    images_preview_digest("https://attachments.f95zone.to/a.png", digest);
    CHECK_STR(digest, "e6c7b1305e654e1fc787b588c506c2a961782e6c");
}

TEST(previews_scan) {
    plat_path_t* dir = test_temp_dir_init();
    m_string_list_t urls;
    m_string_list_init(urls);
    const char* const list[] =
        {"https://a/1.png", "data:image/png", "http://a/2.png", "https://a/3.png"};
    char digests[ARRAY_LEN(list)][IMAGES_DIGEST_SIZE];
    for(size_t i = 0; i < ARRAY_LEN(list); i++) {
        m_string_list_push_back_new(urls);
        m_string_set_cstr(*m_string_list_back(urls), list[i]);
        images_preview_digest(list[i], digests[i]);
    }
    char name[64];
    snprintf(name, sizeof(name), "previews/4/%s.webp", digests[2]);
    layout_write(dir, name, "preview 2");
    // Unfinished download
    snprintf(name, sizeof(name), "previews/4/%s.png.tmp", digests[0]);
    layout_write(dir, name, "partial");
    layout_write(dir, "previews/4/0123456789012345678901234567890123456789.png", "old preview");
    layout_write(dir, "previews/4/notes.txt", "not a preview");

    images_previews_t previews;
    images_previews_init(previews);
    images_previews_scan(dir, 4, urls, previews);
    const size_t count = images_previews_size(previews);
    m_string_t files;
    m_string_init(files);
    for each(images_preview_t*, preview, images_previews_t, previews) {
        m_string_cat_printf(
            files,
            "%s=%s,",
            m_string_get_cstr((*preview)->url),
            m_string_empty_p((*preview)->file) ? "" : "found");
    }
    const bool temp_deleted = !layout_exists(dir, name);
    snprintf(name, sizeof(name), "previews/4/%s.webp", digests[2]);
    const bool kept = layout_exists(dir, name);
    const bool old_deleted = !layout_exists(
        dir,
        "previews/4/0123456789012345678901234567890123456789.png");
    const bool other_kept = layout_exists(dir, "previews/4/notes.txt");

    // Saved under the digest of the url, with the extension of its format
    m_string_t saved;
    m_string_init(saved);
    const bool written = images_preview_save(dir, 4, list[0], "GIF89a", 6, saved);
    images_previews_scan(dir, 4, urls, previews);
    const bool rescanned = !m_string_empty_p((*images_previews_get(previews, 0))->file);

    images_previews_clear(previews);
    m_string_list_clear(urls);
    test_temp_dir_free(dir);
    // Non http urls are skipped like Python
    CHECK_INT(count, 3);
    CHECK_MSTR(files, "https://a/1.png=,http://a/2.png=found,https://a/3.png=,");
    CHECK(kept);
    CHECK(temp_deleted);
    CHECK(old_deleted);
    CHECK(other_kept);
    CHECK(written);
    CHECK(m_string_end_with_str_p(saved, ".gif"));
    CHECK(m_string_start_with_str_p(saved, digests[0]));
    CHECK(rescanned);
    m_string_clear(saved);
    m_string_clear(files);
}

TEST(animation) {
    CHECK(images_format_is_animation("GIF89a..", 8));
    CHECK(images_format_is_animation("GIF87a..", 8));
    // AVIF sequences by their major or a compatible brand, still AVIFs aren't
    CHECK(images_format_is_animation(
        "\0\0\0\x18"
        "ftypavis\0\0\0\0avifmif1",
        24));
    CHECK(images_format_is_animation(
        "\0\0\0\x1C"
        "ftypavif\0\0\0\0avifmif1avis",
        28));
    CHECK(!images_format_is_animation(
        "\0\0\0\x18"
        "ftypavif\0\0\0\0avifmif1",
        24));
    // Past the end of the box
    CHECK(!images_format_is_animation(
        "\0\0\0\x18"
        "ftypavif\0\0\0\0avifmif1avis",
        28));
    CHECK(!images_format_is_animation("\x89PNG\r\n\x1A\n", 8));
    CHECK(!images_format_is_animation("RIFF\0\0\0\0WEBPVP8X", 16));
    CHECK(!images_format_is_animation("", 0));

    char path[512];
    snprintf(path, sizeof(path), "%s/rgbrgb.avifs", TEST_IMAGES_DIR);
    CHECK(images_file_is_animation(path));
    snprintf(path, sizeof(path), "%s/sample.avif", TEST_IMAGES_DIR);
    CHECK(!images_file_is_animation(path));
    CHECK(!images_file_is_animation(TEST_IMAGES_DIR "/missing.gif"));
}

TEST(compress_kind) {
    images_compress_settings_t s = {
        .anim_covers = ANIM_COMPRESS_AV1,
        .anim_previews = ANIM_COMPRESS_AV1,
        .tex = TEX_COMPRESS_DISABLED,
        .tex_covers = true,
    };
    // AV1 without texture compression, only for animations that aren't AVIF yet
    CHECK_INT(images_compress_kind("1.gif", true, false, &s), IMAGES_COMPRESS_AV1);
    CHECK_INT(images_compress_kind("ab.gif", true, true, &s), IMAGES_COMPRESS_AV1);
    CHECK_INT(images_compress_kind("1.avif", true, false, &s), IMAGES_COMPRESS_NONE);
    CHECK_INT(images_compress_kind("1.png", false, false, &s), IMAGES_COMPRESS_NONE);

    // Still images as textures, previews only if enabled
    s.tex = TEX_COMPRESS_BC7;
    CHECK_INT(images_compress_kind("1.png", false, false, &s), IMAGES_COMPRESS_TEXTURE);
    CHECK_INT(images_compress_kind("ab.png", false, true, &s), IMAGES_COMPRESS_NONE);
    CHECK_INT(images_compress_kind("1.gif", true, false, &s), IMAGES_COMPRESS_AV1);
    CHECK_INT(images_compress_kind("1.avif", true, false, &s), IMAGES_COMPRESS_NONE);
    s.tex_previews = true;
    CHECK_INT(images_compress_kind("ab.png", false, true, &s), IMAGES_COMPRESS_TEXTURE);
    s.tex_covers = false;
    CHECK_INT(images_compress_kind("1.png", false, false, &s), IMAGES_COMPRESS_NONE);
    CHECK_INT(images_compress_kind("ab.png", false, true, &s), IMAGES_COMPRESS_TEXTURE);

    // Animations of covers and previews each as set for them
    s.anim_covers = ANIM_COMPRESS_TEXTURE;
    CHECK_INT(images_compress_kind("1.gif", true, false, &s), IMAGES_COMPRESS_TEXTURE);
    CHECK_INT(images_compress_kind("1.avif", true, false, &s), IMAGES_COMPRESS_TEXTURE);
    CHECK_INT(images_compress_kind("ab.gif", true, true, &s), IMAGES_COMPRESS_AV1);
    s.anim_previews = ANIM_COMPRESS_DISABLED;
    CHECK_INT(images_compress_kind("ab.gif", true, true, &s), IMAGES_COMPRESS_NONE);
    s.anim_previews = ANIM_COMPRESS_TEXTURE;
    s.tex_previews = false;
    CHECK_INT(images_compress_kind("ab.gif", true, true, &s), IMAGES_COMPRESS_TEXTURE);
    CHECK_INT(images_compress_kind("ab.png", false, true, &s), IMAGES_COMPRESS_NONE);
    s.anim_covers = ANIM_COMPRESS_AV1;
    CHECK_INT(images_compress_kind("1.gif", true, false, &s), IMAGES_COMPRESS_AV1);
    CHECK_INT(images_compress_kind("ab.avif", true, true, &s), IMAGES_COMPRESS_TEXTURE);
    // Never as textures while texture compression is disabled
    s.tex = TEX_COMPRESS_DISABLED;
    s.tex_covers = true;
    CHECK_INT(images_compress_kind("ab.gif", true, true, &s), IMAGES_COMPRESS_NONE);
    CHECK_INT(images_compress_kind("1.png", false, false, &s), IMAGES_COMPRESS_NONE);

    // Neither
    s.anim_covers = ANIM_COMPRESS_DISABLED;
    s.tex = TEX_COMPRESS_ASTC;
    CHECK_INT(images_compress_kind("1.gif", true, false, &s), IMAGES_COMPRESS_NONE);
    CHECK_INT(images_compress_kind("1.png", false, false, &s), IMAGES_COMPRESS_TEXTURE);

    // Caches have nothing to compress from, Python's are converted for covers only
    s.anim_covers = ANIM_COMPRESS_AV1;
    s.anim_previews = ANIM_COMPRESS_AV1;
    CHECK_INT(images_compress_kind("1.bc7.ktx2", false, false, &s), IMAGES_COMPRESS_NONE);
    CHECK_INT(images_compress_kind("ab.bc7.ktx2", true, true, &s), IMAGES_COMPRESS_NONE);
    CHECK_INT(images_compress_kind("1.bc7.ktx.zst", false, false, &s), IMAGES_COMPRESS_TEXTURE);
    CHECK_INT(images_compress_kind("ab.bc7.ktx.zst", false, true, &s), IMAGES_COMPRESS_NONE);
}

TEST(compress_names) {
    m_string_t name;
    m_string_init(name);
    images_av1_name("-3.gif", name);
    CHECK_MSTR(name, "-3.avif");
    images_av1_name("0123456789012345678901234567890123456789.gif", name);
    CHECK_MSTR(name, "0123456789012345678901234567890123456789.avif");
    images_preview_cache_name(
        "0123456789012345678901234567890123456789.png",
        TEX_COMPRESS_BC7,
        name);
    CHECK_MSTR(name, "0123456789012345678901234567890123456789.bc7.ktx2");
    images_preview_cache_name("abc.webp", TEX_COMPRESS_ASTC, name);
    CHECK_MSTR(name, "abc.astc.ktx2");
    m_string_clear(name);
}

#define LAYOUT_DIGEST_A "0123456789012345678901234567890123456789"
#define LAYOUT_DIGEST_B "abcdefabcdefabcdefabcdefabcdefabcdefabcd"

TEST(previews_compressed) {
    plat_path_t* dir = test_temp_dir_init();
    layout_write(dir, "previews/4/" LAYOUT_DIGEST_A ".bc7.ktx2", "cache");
    layout_write(dir, "previews/4/" LAYOUT_DIGEST_A ".png", "preview");
    layout_write(dir, "previews/4/" LAYOUT_DIGEST_B ".astc.ktx2", "only a cache");
    layout_write(dir, "previews/4/" LAYOUT_DIGEST_B ".avif.tmp", "converting");
    layout_write(dir, "previews/-2/" LAYOUT_DIGEST_B ".gif", "animated");
    layout_write(dir, "previews/-2/notes.txt", "not a preview");
    layout_write(dir, "previews/x/" LAYOUT_DIGEST_A ".png", "not a game");

    // Each preview once, over its caches
    images_preview_files_t files;
    images_preview_files_init(files);
    images_previews_list(dir, files);
    m_string_t list;
    m_string_init(list);
    for each(images_preview_file_t*, file, images_preview_files_t, files) {
        m_string_cat_printf(list, "%d/%s,", (*file)->id, m_string_get_cstr((*file)->file));
    }
    CHECK_INT(images_preview_files_size(files), 3);
    CHECK(m_string_search_cstr(list, "-2/" LAYOUT_DIGEST_B ".gif,") != M_STRING_FAILURE);
    CHECK(m_string_search_cstr(list, "4/" LAYOUT_DIGEST_A ".png,") != M_STRING_FAILURE);
    CHECK(m_string_search_cstr(list, "4/" LAYOUT_DIGEST_B ".astc.ktx2,") != M_STRING_FAILURE);

    // Scanning a game's previews finds them the same way
    m_string_list_t urls;
    m_string_list_init(urls);
    m_string_list_push_back_new(urls);
    m_string_set_cstr(*m_string_list_back(urls), "https://a/1.png");
    char digest[IMAGES_DIGEST_SIZE];
    images_preview_digest("https://a/1.png", digest);
    char name[96];
    snprintf(name, sizeof(name), "previews/5/%s.bc7.ktx2", digest);
    layout_write(dir, name, "cache");
    snprintf(name, sizeof(name), "previews/5/%s.png", digest);
    layout_write(dir, name, "preview");
    images_previews_t previews;
    images_previews_init(previews);
    images_previews_scan(dir, 5, urls, previews);
    snprintf(name, sizeof(name), "%s.png", digest);
    CHECK_INT(images_previews_size(previews), 1);
    CHECK(m_string_equal_cstr_p((*images_previews_get(previews, 0))->file, name));
    images_previews_clear(previews);
    m_string_list_clear(urls);

    // Only the kept file of that preview is left
    images_preview_keep_only(dir, 4, LAYOUT_DIGEST_A ".bc7.ktx2");
    CHECK(!layout_exists(dir, "previews/4/" LAYOUT_DIGEST_A ".png"));
    CHECK(layout_exists(dir, "previews/4/" LAYOUT_DIGEST_A ".bc7.ktx2"));
    CHECK(layout_exists(dir, "previews/4/" LAYOUT_DIGEST_B ".astc.ktx2"));

    m_string_clear(list);
    images_preview_files_clear(files);
    test_temp_dir_free(dir);
}
