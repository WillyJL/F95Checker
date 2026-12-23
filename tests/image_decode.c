#define TEST_SUITE "image_decode"
#include "test.h"

#include "images/decode.h"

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
        for(size_t i = 0; i < frames.count; i++) {
            const SDL_Surface* frame = frames.frames[i];
            if(frame->format != SDL_PIXELFORMAT_RGBA32 || frame->w != frames.width ||
               frame->h != frames.height || frames.durations[i] <= 0.0f) {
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
