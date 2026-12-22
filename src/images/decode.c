#include "decode.h"

#include <SDL3_image/SDL_image.h>

bool images_decode(const char* path, bool animated, images_frames_t* out, m_string_ptr error) {
    *out = (images_frames_t){};
    IMG_Animation* animation = IMG_LoadAnimation(path);
    if(animation == NULL || animation->count < 1) {
        m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
        IMG_FreeAnimation(animation);
        return false;
    }
    const size_t count = animated ? (size_t)animation->count : 1;
    out->width = animation->w;
    out->height = animation->h;
    out->frames = calloc(count, sizeof(SDL_Surface*));
    out->durations = calloc(count, sizeof(float32_t));
    for(size_t i = 0; i < count; i++) {
        SDL_Surface* frame = SDL_ConvertSurface(animation->frames[i], SDL_PIXELFORMAT_RGBA32);
        if(frame == NULL) {
            m_string_printf(error, "Can't convert the image: %s", SDL_GetError());
            IMG_FreeAnimation(animation);
            images_frames_free(out);
            return false;
        }
        out->frames[i] = frame;
        out->count++;
        // Like Python, which follows browsers for missing durations
        const int32_t delay = animation->delays[i];
        out->durations[i] = (float32_t)(delay < 1 ? 100 : delay) / 1000.0f;
    }
    IMG_FreeAnimation(animation);
    return true;
}

void images_frames_free(images_frames_t* frames) {
    for(size_t i = 0; i < frames->count; i++) {
        SDL_DestroySurface(frames->frames[i]);
    }
    free(frames->frames);
    free(frames->durations);
    *frames = (images_frames_t){};
}
