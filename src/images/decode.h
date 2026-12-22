#pragma once

#include <plat/plat.h>
#include <SDL3/SDL.h>

typedef struct {
    int32_t width;
    int32_t height;
    // RGBA32, all the same size
    SDL_Surface** frames;
    // In seconds
    float32_t* durations;
    size_t count;
} images_frames_t;

// Only the first frame unless animated. False with the error if it can't be decoded.
bool images_decode(const char* path, bool animated, images_frames_t* out, m_string_ptr error);
void images_frames_free(images_frames_t* frames);
