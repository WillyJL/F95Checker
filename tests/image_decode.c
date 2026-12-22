#define TEST_SUITE "image_decode"
#include "test.h"

#include <SDL3_image/SDL_image.h>

static const char* image_decode_path(const char* name) {
    static char path[512];
    snprintf(path, sizeof(path), "%s/%s", TEST_IMAGES_DIR, name);
    return path;
}

static bool image_decode_loads(const char* name) {
    SDL_Surface* surface = IMG_Load(image_decode_path(name));
    const bool loaded = surface != NULL && surface->w > 0 && surface->h > 0;
    SDL_DestroySurface(surface);
    return loaded;
}

static int32_t image_decode_frames(const char* name) {
    IMG_Animation* animation = IMG_LoadAnimation(image_decode_path(name));
    if(animation == NULL) return 0;
    const int32_t frames = animation->count;
    IMG_FreeAnimation(animation);
    return frames;
}

TEST(formats) {
    CHECK(image_decode_loads("sample.avif"));
    CHECK(image_decode_loads("palette.gif"));
    CHECK(image_decode_loads("sample.jpg"));
    CHECK(image_decode_loads("sample.png"));
    CHECK(image_decode_loads("sample.webp"));
}

TEST(animations) {
    CHECK(image_decode_frames("rgbrgb.avifs") > 1);
    CHECK(image_decode_frames("rgbrgb.gif") > 1);
    CHECK(image_decode_frames("rgbrgb.png") > 1);
    CHECK(image_decode_frames("rgbrgb.webp") > 1);
}
