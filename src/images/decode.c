#include "decode.h"

#include <SDL3_image/SDL_image.h>

// SDL_image 3.4.10 recurses forever on GIFs its animation decoder rejects: it falls back to the
// single image loader, which uses the animation decoder again. Every round rewinds the file and
// stops when that fails, so rewinding is refused after twice what valid images need. Each round
// leaks its decoder inside SDL_image, so the limit is kept low.
#define IMAGES_REWINDS_MAX 16

typedef struct {
    SDL_IOStream* file;
    int32_t rewinds;
} images_guard_t;

static Sint64 SDLCALL images_guard_size(void* userdata) {
    images_guard_t* guard = userdata;
    return SDL_GetIOSize(guard->file);
}

static Sint64 SDLCALL images_guard_seek(void* userdata, Sint64 offset, SDL_IOWhence whence) {
    images_guard_t* guard = userdata;
    if(offset == 0 && whence == SDL_IO_SEEK_SET && ++guard->rewinds > IMAGES_REWINDS_MAX) {
        SDL_SetError("Malformed image");
        return -1;
    }
    return SDL_SeekIO(guard->file, offset, whence);
}

static size_t SDLCALL
    images_guard_read(void* userdata, void* ptr, size_t size, SDL_IOStatus* status) {
    images_guard_t* guard = userdata;
    const size_t read = SDL_ReadIO(guard->file, ptr, size);
    *status = SDL_GetIOStatus(guard->file);
    return read;
}

static bool SDLCALL images_guard_close(void* userdata) {
    images_guard_t* guard = userdata;
    const bool closed = SDL_CloseIO(guard->file);
    free(guard);
    return closed;
}

static SDL_IOStream* images_guard_open(const char* path) {
    SDL_IOStream* file = SDL_IOFromFile(path, "rb");
    if(file == NULL) return NULL;
    images_guard_t* guard = malloc(sizeof(images_guard_t));
    *guard = (images_guard_t){.file = file};
    SDL_IOStreamInterface interface;
    SDL_INIT_INTERFACE(&interface);
    interface.size = images_guard_size;
    interface.seek = images_guard_seek;
    interface.read = images_guard_read;
    interface.close = images_guard_close;
    SDL_IOStream* stream = SDL_OpenIO(&interface, guard);
    if(stream == NULL) {
        SDL_CloseIO(file);
        free(guard);
    }
    return stream;
}

bool images_decode(const char* path, bool animated, images_frames_t* out, m_string_ptr error) {
    *out = (images_frames_t){};
    SDL_IOStream* stream = images_guard_open(path);
    IMG_Animation* animation = stream != NULL ? IMG_LoadAnimation_IO(stream, true) : NULL;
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
