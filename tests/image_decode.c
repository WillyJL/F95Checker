#define TEST_SUITE "image_decode"
#include "test.h"

#include "images/decode.h"
#include "images/format.h"

#include <SDL3_image/SDL_image.h>

#include <basis/basisu/zstd/zstd.h>

// Frame count, 0 if it failed
static size_t image_decode_count(const char* name, bool animated) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", TEST_IMAGES_DIR, name);
    images_frames_t frames;
    m_string_t error;
    m_string_init(error);
    size_t count = 0;
    if(images_decode(path, animated, NULL, &frames, error)) {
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

// Decodes a copy of sample.avif with the transfer in its colr box replaced, false if it can't
static bool image_decode_avif_transfer(
    plat_path_t* dir,
    uint16_t transfer,
    images_frames_t* frames) {
    size_t size;
    uint8_t* data = SDL_LoadFile(TEST_IMAGES_DIR "/sample.avif", &size);
    if(data == NULL) return false;
    bool ok = false;
    for(size_t i = 0; i + 14 <= size; i++) {
        if(memcmp(data + i, "colrnclx", 8) == 0) {
            data[i + 10] = (uint8_t)(transfer >> 8);
            data[i + 11] = (uint8_t)transfer;
            ok = true;
            break;
        }
    }
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "transfer.avif");
    ok = ok && plat_path_write_raw(path, data, size);
    SDL_free(data);
    m_string_t error;
    m_string_init(error);
    ok = ok && images_decode(plat_path_cstr(path), false, NULL, frames, error);
    m_string_clear(error);
    plat_path_free(path);
    return ok;
}

TEST(avif_colors_as_srgb) {
    plat_path_t* dir = test_temp_dir_init();
    images_frames_t srgb;
    CHECK(image_decode_avif_transfer(dir, SDL_TRANSFER_CHARACTERISTICS_SRGB, &srgb));
    // Used to be brightened as if they were linear
    const uint16_t transfers[] = {
        SDL_TRANSFER_CHARACTERISTICS_BT709,
        SDL_TRANSFER_CHARACTERISTICS_UNSPECIFIED,
    };
    for(size_t t = 0; t < SDL_arraysize(transfers); t++) {
        images_frames_t other;
        CHECK(image_decode_avif_transfer(dir, transfers[t], &other));
        CHECK(other.frame_size == srgb.frame_size);
        CHECK(memcmp(other.frames[0], srgb.frames[0], srgb.frame_size) == 0);
        images_frames_free(&other);
    }
    images_frames_free(&srgb);
    test_temp_dir_free(dir);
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
    const bool decoded = images_decode(plat_path_cstr(path), true, NULL, &frames, error);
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
    const bool missing = images_decode(TEST_IMAGES_DIR "/missing.png", true, NULL, &frames, error);
    const bool not_image = images_decode(TEST_IMAGES_DIR "/README.md", true, NULL, &frames, error);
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
    bool ok = images_decode(path, true, NULL, &frames, error);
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
        ok = images_decode_cache(plat_path_cstr(cache), true, gpu, NULL, out, error);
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
    const bool decoded = images_decode(path, true, NULL, &source, error);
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

// Animated caches wait for a GIF slot like the animations they're from
TEST(cache_is_animation) {
    m_string_t error;
    m_string_init(error);
    bool animation[2] = {};
    const char* samples[] = {"rgbrgb.gif", "sample.png"};
    for(size_t i = 0; i < ARRAY_LEN(samples); i++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", TEST_IMAGES_DIR, samples[i]);
        images_frames_t frames;
        CHECK(images_decode(path, true, NULL, &frames, error));
        size_t size;
        void* data = images_compress(&frames, TEX_COMPRESS_BC7, 2, &size, error);
        CHECK(data != NULL);
        animation[i] = images_format_is_animation(data, size);
        free(data);
        images_frames_free(&frames);
    }
    m_string_clear(error);
    CHECK(animation[0]);
    CHECK(!animation[1]);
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
        NULL,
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
    if(images_decode(path, false, NULL, &source, error)) {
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

// Encoded to AVIF and decoded back like the app does, false if either fails
static bool image_av1_roundtrip(const images_frames_t* source, images_frames_t* out) {
    m_string_t error;
    m_string_init(error);
    size_t size;
    void* data = images_compress_av1(source, 2, &size, error);
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "anim.avif");
    bool ok = data != NULL && plat_path_write_raw(path, data, size);
    free(data);
    ok = ok && images_decode(plat_path_cstr(path), true, NULL, out, error);
    if(!ok) PLAT_LOG_E("Test", "%s", m_string_get_cstr(error));
    plat_path_free(path);
    test_temp_dir_free(dir);
    m_string_clear(error);
    return ok;
}

TEST(av1_animated) {
    char path[512];
    snprintf(path, sizeof(path), "%s/rgbrgb.gif", TEST_IMAGES_DIR);
    m_string_t error;
    m_string_init(error);
    images_frames_t source;
    images_frames_t frames = {};
    CHECK(images_decode(path, true, NULL, &source, error));
    CHECK(image_av1_roundtrip(&source, &frames));
    CHECK(frames.count > 1);
    CHECK_INT(frames.count, source.count);
    CHECK(frames.width == source.width && frames.height == source.height);
    bool durations = true;
    float32_t diff = 255.0f;
    if(frames.count == source.count && frames.frame_size == source.frame_size) {
        uint64_t total = 0;
        for(size_t i = 0; i < frames.count; i++) {
            durations &= fabsf(frames.durations[i] - source.durations[i]) < 0.0015f;
            for(size_t b = 0; b < source.frame_size; b++) {
                total += (uint64_t)abs(
                    (int32_t)source.frames[i][b] - (int32_t)frames.frames[i][b]);
            }
        }
        diff = (float32_t)total / (float32_t)(source.frame_size * source.count);
    }
    PLAT_LOG_D("Test", "Average error AV1 %.2f", (double)diff);
    CHECK(durations);
    CHECK(diff < 6.0f);
    images_frames_free(&frames);
    images_frames_free(&source);
    m_string_clear(error);
}

TEST(av1_alpha) {
    // Odd sized, transparent on the left and opaque red on the right
    const uint32_t width = 37, height = 21;
    images_frames_t source = {
        .width = width,
        .height = height,
        .pixels = IMAGES_PIXELS_RGBA32,
        .frame_size = (size_t)width * height * 4,
        .count = 2,
    };
    source.frames = malloc(2 * sizeof(uint8_t*));
    source.durations = malloc(2 * sizeof(float32_t));
    for(size_t i = 0; i < 2; i++) {
        source.frames[i] = calloc(1, source.frame_size);
        source.durations[i] = 0.2f;
        for(uint32_t y = 0; y < height; y++) {
            for(uint32_t x = width / 2; x < width; x++) {
                uint8_t* pixel = source.frames[i] + ((size_t)y * width + x) * 4;
                pixel[0] = 255;
                pixel[3] = 255;
            }
        }
    }
    images_frames_t frames = {};
    CHECK(image_av1_roundtrip(&source, &frames));
    CHECK_INT(frames.count, 2);
    if(frames.count == 2 && frames.width == width) {
        const uint8_t* left = frames.frames[1] + ((size_t)(height / 2) * width + 2) * 4;
        const uint8_t* right = frames.frames[1] + ((size_t)(height / 2) * width + width - 3) * 4;
        CHECK(left[3] < 8);
        CHECK(right[3] > 247);
        CHECK(right[0] > 230 && right[1] < 25 && right[2] < 25);
    }
    images_frames_free(&frames);
    images_frames_free(&source);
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
    CHECK(images_decode_python_cache(plat_path_cstr(path), true, gpu, NULL, &frames, error));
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
    CHECK(images_decode(source_path, false, NULL, &source, error));
    CHECK(images_decode_python_cache(
        plat_path_cstr(path),
        false,
        (images_gpu_formats_t){},
        NULL,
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
        NULL,
        &frames,
        error);
    char zst[64];
    const size_t size = ZSTD_compress(zst, sizeof(zst), "not a ktx", 9, 3);
    plat_path_write_raw(path, zst, size);
    const bool not_ktx = images_decode_python_cache(
        plat_path_cstr(path),
        true,
        (images_gpu_formats_t){},
        NULL,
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

typedef enum {
    IMAGE_STREAM_SOURCE,
    IMAGE_STREAM_CACHE,
    IMAGE_STREAM_PYTHON_CACHE,
} image_stream_kind_t;

typedef struct {
    images_frames_t got;
    // Returns false for this frame
    size_t stop_at;
    // Each frame came with the ones before counted
    bool counted;
} image_stream_t;

static bool image_stream_frame(
    void* ctx,
    const images_frames_t* frames,
    uint8_t* pixels,
    float32_t duration) {
    image_stream_t* stream = ctx;
    stream->counted = stream->counted && frames->count == stream->got.count;
    if(stream->got.count == stream->stop_at) {
        free(pixels);
        return false;
    }
    images_frames_t* got = &stream->got;
    got->width = frames->width;
    got->height = frames->height;
    got->pixels = frames->pixels;
    got->frame_size = frames->frame_size;
    got->frames = realloc(got->frames, (got->count + 1) * sizeof(uint8_t*));
    got->durations = realloc(got->durations, (got->count + 1) * sizeof(float32_t));
    got->frames[got->count] = pixels;
    got->durations[got->count] = duration;
    got->count++;
    return true;
}

static bool image_stream_decode(
    image_stream_kind_t kind,
    const char* path,
    bool animated,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error) {
    const images_gpu_formats_t gpu = {.bc7 = true};
    switch(kind) {
    case IMAGE_STREAM_SOURCE:
        return images_decode(path, animated, stream, out, error);
    case IMAGE_STREAM_CACHE:
        return images_decode_cache(path, animated, gpu, stream, out, error);
    case IMAGE_STREAM_PYTHON_CACHE:
        return images_decode_python_cache(path, animated, gpu, stream, out, error);
    }
    return false;
}

static bool image_frames_same(const images_frames_t* a, const images_frames_t* b) {
    bool same = a->width == b->width && a->height == b->height && a->pixels == b->pixels &&
                a->frame_size == b->frame_size && a->count == b->count;
    for(size_t i = 0; same && i < a->count; i++) {
        same = memcmp(a->frames[i], b->frames[i], a->frame_size) == 0 &&
               a->durations[i] == b->durations[i];
    }
    return same;
}

// Streamed frames are the same as collected ones, in order, and stop when asked
static void image_stream_check(image_stream_kind_t kind) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    m_string_t error;
    m_string_init(error);
    images_frames_t frames = {};
    switch(kind) {
    case IMAGE_STREAM_SOURCE:
        plat_path_set(path, TEST_IMAGES_DIR "/rgbrgb.gif");
        break;
    case IMAGE_STREAM_CACHE: {
        plat_path_join(path, "1.bc7.ktx2");
        CHECK(images_decode(TEST_IMAGES_DIR "/rgbrgb.gif", true, NULL, &frames, error));
        size_t size;
        void* data = images_compress(&frames, TEX_COMPRESS_BC7, 2, &size, error);
        CHECK(data != NULL && plat_path_write_raw(path, data, size));
        free(data);
        images_frames_free(&frames);
        break;
    }
    case IMAGE_STREAM_PYTHON_CACHE:
        plat_path_join(path, "1.bc7.ktx.zst");
        CHECK(image_python_cache_write("rgbrgb.gif", TEX_COMPRESS_BC7, path, &frames));
        images_frames_free(&frames);
        break;
    }

    const char* file = plat_path_cstr(path);
    CHECK(image_stream_decode(kind, file, true, NULL, &frames, error));
    image_stream_t all = {.stop_at = SIZE_MAX, .counted = true};
    const images_stream_t stream_all = {.func = image_stream_frame, .ctx = &all};
    images_frames_t info;
    CHECK(image_stream_decode(kind, file, true, &stream_all, &info, error));
    CHECK(frames.count > 1);
    CHECK(image_frames_same(&frames, &all.got));
    CHECK(all.counted);
    CHECK_INT(info.count, frames.count);
    CHECK(info.frames == NULL && info.durations == NULL);

    image_stream_t stopped = {.stop_at = 1, .counted = true};
    const images_stream_t stream_stopped = {.func = image_stream_frame, .ctx = &stopped};
    CHECK(!image_stream_decode(kind, file, true, &stream_stopped, &info, error));
    CHECK_INT(stopped.got.count, 1);

    image_stream_t still = {.stop_at = SIZE_MAX, .counted = true};
    const images_stream_t stream_still = {.func = image_stream_frame, .ctx = &still};
    CHECK(image_stream_decode(kind, file, false, &stream_still, &info, error));
    CHECK_INT(still.got.count, 1);

    // A decoder continues where it was, its frames are the same as decoding at once
    static const images_source_t sources[] = {
        [IMAGE_STREAM_SOURCE] = IMAGES_SOURCE_ORIGINAL,
        [IMAGE_STREAM_CACHE] = IMAGES_SOURCE_CACHE,
        [IMAGE_STREAM_PYTHON_CACHE] = IMAGES_SOURCE_PYTHON_CACHE,
    };
    images_decoder_t* decoder = images_decoder_open(
        file,
        sources[kind],
        true,
        (images_gpu_formats_t){.bc7 = true},
        error);
    CHECK(decoder != NULL);
    image_stream_t resumed = {.stop_at = SIZE_MAX, .counted = true};
    for(int32_t chunk = 0; chunk < 3 && decoder != NULL; chunk++) {
        for(int32_t i = 0; i < chunk + 1; i++) {
            float32_t duration;
            uint8_t* pixels = images_decoder_next(decoder, &duration, error);
            if(pixels == NULL) break;
            image_stream_frame(&resumed, images_decoder_info(decoder), pixels, duration);
        }
    }
    float32_t duration;
    const bool end = decoder != NULL && images_decoder_next(decoder, &duration, error) == NULL &&
                     m_string_empty_p(error);
    images_decoder_close(decoder);
    CHECK(end);
    CHECK(image_frames_same(&frames, &resumed.got));
    images_frames_free(&resumed.got);

    images_frames_free(&frames);
    images_frames_free(&all.got);
    images_frames_free(&stopped.got);
    images_frames_free(&still.got);
    m_string_clear(error);
    plat_path_free(path);
    test_temp_dir_free(dir);
}

TEST(stream) {
    image_stream_check(IMAGE_STREAM_SOURCE);
    image_stream_check(IMAGE_STREAM_CACHE);
    image_stream_check(IMAGE_STREAM_PYTHON_CACHE);
}

// Notifications write the app icon as a PNG for the server
TEST(save_png) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, "icon.png");
    const uint32_t pixels[4] = {0xFF0000FF, 0xFF00FF00, 0xFFFF0000, 0x80FFFFFF};
    SDL_Surface*
        surface = SDL_CreateSurfaceFrom(2, 2, SDL_PIXELFORMAT_ABGR8888, (void*)pixels, 2 * 4);
    const bool saved = surface != NULL && IMG_SavePNG(surface, plat_path_cstr(path));
    SDL_DestroySurface(surface);
    m_string_t error;
    m_string_init(error);
    images_frames_t frames = {};
    const bool decoded = saved && images_decode(plat_path_cstr(path), false, NULL, &frames, error);
    const bool same = decoded && frames.width == 2 && frames.height == 2 &&
                      memcmp(frames.frames[0], pixels, sizeof(pixels)) == 0;
    images_frames_free(&frames);
    m_string_clear(error);
    plat_path_free(path);
    test_temp_dir_free(dir);
    CHECK(saved);
    CHECK(same);
}
