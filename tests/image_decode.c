#define TEST_SUITE "image_decode"
#include "test.h"

#include "images/decode.h"

#include <basis/basisu/zstd/zstd.h>

// Frame count, 0 if it failed
static size_t image_decode_count(const char* name, bool animated) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", TEST_IMAGES_DIR, name);
    images_frames_t frames;
    m_string_t error;
    m_string_init(error);
    size_t count = 0;
    if(images_decode(path, animated, &frames, error)) {
        count = frames.count;
        if(frames.pixels != IMAGES_PIXELS_RGBA32 ||
           frames.frame_size != (size_t)frames.width * frames.height * 4) {
            count = 0;
        }
        for(size_t i = 0; i < frames.count; i++) {
            if(frames.frames[i] == NULL || frames.durations[i] <= 0.0f) {
                count = 0;
            }
        }
        images_frames_free(&frames);
    }
    m_string_clear(error);
    return count;
}

TEST(formats) {
    CHECK_INT(image_decode_count("sample.avif", true), 1);
    CHECK_INT(image_decode_count("palette.gif", true), 1);
    CHECK_INT(image_decode_count("sample.jpg", true), 1);
    CHECK_INT(image_decode_count("sample.png", true), 1);
    CHECK_INT(image_decode_count("sample.webp", true), 1);
}

TEST(animations) {
    CHECK(image_decode_count("rgbrgb.avifs", true) > 1);
    CHECK(image_decode_count("rgbrgb.gif", true) > 1);
    CHECK(image_decode_count("rgbrgb.png", true) > 1);
    CHECK(image_decode_count("rgbrgb.webp", true) > 1);
    CHECK_INT(image_decode_count("rgbrgb.gif", false), 1);
}

TEST(broken_gif) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "broken.gif");
    plat_path_write_raw(path, "GIF89a broken", 13);
    m_string_t error;
    m_string_init(error);
    images_frames_t frames;
    // Used to overflow the stack in SDL_image
    const bool decoded = images_decode(plat_path_cstr(path), true, &frames, error);
    CHECK(!decoded);
    CHECK(!m_string_empty_p(error));
    m_string_clear(error);
    plat_path_free(path);
    test_temp_dir_free(dir);
}

TEST(invalid) {
    m_string_t error;
    m_string_init(error);
    images_frames_t frames;
    const bool missing = images_decode(TEST_IMAGES_DIR "/missing.png", true, &frames, error);
    const bool not_image = images_decode(TEST_IMAGES_DIR "/README.md", true, &frames, error);
    CHECK(!missing);
    CHECK(!not_image);
    CHECK(!m_string_empty_p(error));
    m_string_clear(error);
}

// Compressed to a cache file and read back
static bool image_decode_cache(
    const char* name,
    tex_compress_t format,
    images_gpu_formats_t gpu,
    images_frames_t* out) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", TEST_IMAGES_DIR, name);
    m_string_t error;
    m_string_init(error);
    images_frames_t frames;
    bool ok = images_decode(path, true, &frames, error);
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* cache = plat_path_dup(dir);
    plat_path_join(cache, "cache.ktx2");
    if(ok) {
        size_t size;
        void* data = images_compress(&frames, format, 2, &size, error);
        ok = data != NULL && plat_path_write_raw(cache, data, size);
        free(data);
        images_frames_free(&frames);
    }
    if(ok) {
        ok = images_decode_cache(plat_path_cstr(cache), true, gpu, out, error);
    }
    plat_path_free(cache);
    test_temp_dir_free(dir);
    m_string_clear(error);
    return ok;
}

TEST(cache_formats) {
    images_frames_t frames;
    // Uploaded as they are when supported
    CHECK(image_decode_cache(
        "sample.png",
        TEX_COMPRESS_BC7,
        (images_gpu_formats_t){.bc7 = true},
        &frames));
    CHECK_INT(frames.pixels, IMAGES_PIXELS_BC7);
    CHECK_INT(frames.count, 1);
    // 16 bytes per 4x4 block
    CHECK_INT(frames.frame_size, (size_t)((frames.width + 3) / 4) * ((frames.height + 3) / 4) * 16);
    images_frames_free(&frames);

    CHECK(image_decode_cache(
        "sample.png",
        TEX_COMPRESS_ASTC,
        (images_gpu_formats_t){.astc_6x6 = true},
        &frames));
    CHECK_INT(frames.pixels, IMAGES_PIXELS_ASTC_6X6);
    CHECK_INT(frames.frame_size, (size_t)((frames.width + 5) / 6) * ((frames.height + 5) / 6) * 16);
    images_frames_free(&frames);

    // Converted when the GPU can't use them
    CHECK(image_decode_cache(
        "sample.png",
        TEX_COMPRESS_ASTC,
        (images_gpu_formats_t){.bc7 = true},
        &frames));
    CHECK_INT(frames.pixels, IMAGES_PIXELS_BC7);
    images_frames_free(&frames);
    CHECK(image_decode_cache("sample.png", TEX_COMPRESS_BC7, (images_gpu_formats_t){}, &frames));
    CHECK_INT(frames.pixels, IMAGES_PIXELS_RGBA32);
    CHECK_INT(frames.frame_size, (size_t)frames.width * frames.height * 4);
    images_frames_free(&frames);
}

TEST(cache_animated) {
    char path[512];
    snprintf(path, sizeof(path), "%s/rgbrgb.gif", TEST_IMAGES_DIR);
    m_string_t error;
    m_string_init(error);
    images_frames_t source;
    const bool decoded = images_decode(path, true, &source, error);
    images_frames_t frames = {};
    const bool cached = image_decode_cache(
        "rgbrgb.gif",
        TEX_COMPRESS_BC7,
        (images_gpu_formats_t){.bc7 = true},
        &frames);
    CHECK(decoded);
    CHECK(cached);
    CHECK(frames.count > 1);
    CHECK_INT(frames.count, source.count);
    bool durations = true;
    for(size_t i = 0; i < frames.count && i < source.count; i++) {
        durations &= fabsf(frames.durations[i] - source.durations[i]) < 0.0015f;
    }
    CHECK(durations);
    images_frames_free(&frames);
    images_frames_free(&source);
    m_string_clear(error);
}

TEST(cache_invalid) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* cache = plat_path_dup(dir);
    plat_path_join(cache, "broken.ktx2");
    plat_path_write_raw(cache, "not a texture", 13);
    m_string_t error;
    m_string_init(error);
    images_frames_t frames;
    const bool decoded = images_decode_cache(
        plat_path_cstr(cache),
        true,
        (images_gpu_formats_t){},
        &frames,
        error);
    CHECK(!decoded);
    CHECK(!m_string_empty_p(error));
    m_string_clear(error);
    plat_path_free(cache);
    test_temp_dir_free(dir);
}

// Average difference per channel of the cache, read back uncompressed, to the original
static float32_t image_decode_cache_error(tex_compress_t format) {
    char path[512];
    snprintf(path, sizeof(path), "%s/sample.png", TEST_IMAGES_DIR);
    m_string_t error;
    m_string_init(error);
    images_frames_t source;
    images_frames_t frames;
    float32_t diff = 255.0f;
    if(images_decode(path, false, &source, error)) {
        if(image_decode_cache("sample.png", format, (images_gpu_formats_t){}, &frames)) {
            uint64_t total = 0;
            for(size_t i = 0; i < source.frame_size; i++) {
                total += (uint64_t)abs(
                    (int32_t)source.frames[0][i] - (int32_t)frames.frames[0][i]);
            }
            diff = (float32_t)total / (float32_t)source.frame_size;
            images_frames_free(&frames);
        }
        images_frames_free(&source);
    }
    m_string_clear(error);
    return diff;
}

TEST(cache_quality) {
    const float32_t bc7 = image_decode_cache_error(TEX_COMPRESS_BC7);
    const float32_t astc = image_decode_cache_error(TEX_COMPRESS_ASTC);
    PLAT_LOG_D("Test", "Average error BC7 %.2f ASTC %.2f", (double)bc7, (double)astc);
    CHECK(bc7 < 3.0f);
    CHECK(astc < 6.0f);
}

static void image_ktx_u32(m_bstring_ptr ktx, uint32_t value) {
    m_bstring_push_back_bytes(ktx, 4, &value);
}

// Written like Python's _compress_ktx_encode(), from the frames of our own cache
static bool image_python_cache_write(
    const char* name,
    tex_compress_t format,
    plat_path_t* path,
    images_frames_t* blocks) {
    const bool bc7 = format == TEX_COMPRESS_BC7;
    if(!image_decode_cache(
           name,
           format,
           (images_gpu_formats_t){.bc7 = bc7, .astc_6x6 = !bc7},
           blocks)) {
        return false;
    }
    m_bstring_t ktx;
    m_bstring_init(ktx);
    m_bstring_push_back_bytes(ktx, 12, "\xABKTX 11\xBB\r\n\x1A\n");
    const uint32_t header[] = {
        0x04030201,
        0,
        1,
        0,
        bc7 ? 0x8E8C : 0x93B4,
        0x1908,
        blocks->width,
        blocks->height,
        0,
        blocks->count > 1 ? (uint32_t)blocks->count : 0,
        1,
        1,
    };
    for(size_t i = 0; i < ARRAY_LEN(header); i++) {
        image_ktx_u32(ktx, header[i]);
    }
    if(blocks->count > 1) {
        image_ktx_u32(ktx, 16 + 4 * (uint32_t)blocks->count);
        image_ktx_u32(ktx, 12 + 4 * (uint32_t)blocks->count);
        m_bstring_push_back_bytes(ktx, 12, "durationsms");
        for(size_t i = 0; i < blocks->count; i++) {
            image_ktx_u32(ktx, (uint32_t)lroundf(blocks->durations[i] * 1000.0f));
        }
    } else {
        image_ktx_u32(ktx, 0);
    }
    for(size_t i = 0; i < blocks->count; i++) {
        image_ktx_u32(ktx, (uint32_t)blocks->frame_size);
        m_bstring_push_back_bytes(ktx, blocks->frame_size, blocks->frames[i]);
    }
    const size_t size = m_bstring_size(ktx);
    const size_t bound = ZSTD_compressBound(size);
    void* zst = malloc(bound);
    const size_t zst_size = ZSTD_compress(zst, bound, m_bstring_view(ktx, 0, size), size, 3);
    const bool written = !ZSTD_isError(zst_size) && plat_path_write_raw(path, zst, zst_size);
    free(zst);
    m_bstring_clear(ktx);
    return written;
}

static void image_python_cache_check(const char* name, tex_compress_t format) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, format == TEX_COMPRESS_BC7 ? "1.bc7.ktx.zst" : "1.astc.ktx.zst");
    images_frames_t blocks;
    CHECK(image_python_cache_write(name, format, path, &blocks));
    m_string_t error;
    m_string_init(error);

    // As is when the GPU supports it
    images_frames_t frames;
    const images_gpu_formats_t gpu = {
        .bc7 = format == TEX_COMPRESS_BC7,
        .astc_6x6 = format == TEX_COMPRESS_ASTC};
    CHECK(images_decode_python_cache(plat_path_cstr(path), true, gpu, &frames, error));
    CHECK_INT(frames.pixels, blocks.pixels);
    CHECK_INT(frames.count, blocks.count);
    CHECK_INT(frames.width, blocks.width);
    bool same = frames.frame_size == blocks.frame_size;
    for(size_t i = 0; same && i < frames.count; i++) {
        same = memcmp(frames.frames[i], blocks.frames[i], frames.frame_size) == 0 &&
               fabsf(frames.durations[i] - blocks.durations[i]) < 0.0015f;
    }
    CHECK(same);
    images_frames_free(&frames);

    // Else converted, close to the original
    char source_path[512];
    snprintf(source_path, sizeof(source_path), "%s/%s", TEST_IMAGES_DIR, name);
    images_frames_t source;
    CHECK(images_decode(source_path, false, &source, error));
    CHECK(images_decode_python_cache(
        plat_path_cstr(path),
        false,
        (images_gpu_formats_t){},
        &frames,
        error));
    CHECK_INT(frames.pixels, IMAGES_PIXELS_RGBA32);
    CHECK_INT(frames.count, 1);
    CHECK_INT(frames.frame_size, source.frame_size);
    uint64_t total = 0;
    for(size_t i = 0; i < source.frame_size && frames.frame_size == source.frame_size; i++) {
        total += (uint64_t)abs((int32_t)source.frames[0][i] - (int32_t)frames.frames[0][i]);
    }
    CHECK((float32_t)total / (float32_t)source.frame_size < 6.0f);
    images_frames_free(&frames);
    images_frames_free(&source);
    images_frames_free(&blocks);
    m_string_clear(error);
    plat_path_free(path);
    test_temp_dir_free(dir);
}

TEST(python_cache) {
    image_python_cache_check("sample.png", TEX_COMPRESS_BC7);
    image_python_cache_check("sample.png", TEX_COMPRESS_ASTC);
    image_python_cache_check("rgbrgb.gif", TEX_COMPRESS_BC7);
}

TEST(python_cache_invalid) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "1.bc7.ktx.zst");
    m_string_t error;
    m_string_init(error);
    images_frames_t frames;

    plat_path_write_raw(path, "not zstd", 8);
    const bool not_zstd = images_decode_python_cache(
        plat_path_cstr(path),
        true,
        (images_gpu_formats_t){},
        &frames,
        error);
    char zst[64];
    const size_t size = ZSTD_compress(zst, sizeof(zst), "not a ktx", 9, 3);
    plat_path_write_raw(path, zst, size);
    const bool not_ktx = images_decode_python_cache(
        plat_path_cstr(path),
        true,
        (images_gpu_formats_t){},
        &frames,
        error);
    const bool explained = m_string_start_with_str_p(error, "KTX malformed");

    m_string_clear(error);
    plat_path_free(path);
    test_temp_dir_free(dir);
    CHECK(!not_zstd);
    CHECK(!not_ktx);
    CHECK(explained);
}
