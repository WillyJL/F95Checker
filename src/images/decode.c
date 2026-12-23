#include "decode.h"

#include <basis/basis.h>
#include <SDL3_image/SDL_image.h>

// Like Python, which follows browsers for missing durations
static float32_t images_duration(int64_t ms) {
    return (float32_t)(ms < 1 ? 100 : ms) / 1000.0f;
}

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
    out->width = (uint32_t)animation->w;
    out->height = (uint32_t)animation->h;
    out->pixels = IMAGES_PIXELS_RGBA32;
    out->frame_size = (size_t)out->width * out->height * 4;
    out->frames = calloc(count, sizeof(uint8_t*));
    out->durations = calloc(count, sizeof(float32_t));
    for(size_t i = 0; i < count; i++) {
        SDL_Surface* frame = SDL_ConvertSurface(animation->frames[i], SDL_PIXELFORMAT_RGBA32);
        if(frame == NULL || (uint32_t)frame->w != out->width ||
           (uint32_t)frame->h != out->height) {
            m_string_printf(error, "Can't convert the image: %s", SDL_GetError());
            SDL_DestroySurface(frame);
            IMG_FreeAnimation(animation);
            images_frames_free(out);
            return false;
        }
        const size_t row = (size_t)out->width * 4;
        uint8_t* pixels = malloc(out->frame_size);
        for(uint32_t y = 0; y < out->height; y++) {
            memcpy(
                pixels + y * row,
                (const uint8_t*)frame->pixels + (size_t)y * (size_t)frame->pitch,
                row);
        }
        SDL_DestroySurface(frame);
        out->frames[i] = pixels;
        out->durations[i] = images_duration(animation->delays[i]);
        out->count++;
    }
    IMG_FreeAnimation(animation);
    return true;
}

bool images_decode_cache(
    const char* path,
    bool animated,
    images_gpu_formats_t gpu,
    images_frames_t* out,
    m_string_ptr error) {
    *out = (images_frames_t){};
    size_t size;
    void* data = SDL_LoadFile(path, &size);
    if(data == NULL) {
        m_string_printf(error, "Can't read the image: %s", SDL_GetError());
        return false;
    }
    basis_image_t image;
    char basis_error[128];
    const bool decoded = basis_decode(
        data,
        size,
        gpu.bc7,
        gpu.astc_6x6,
        animated ? 0 : 1,
        &image,
        basis_error,
        sizeof(basis_error));
    SDL_free(data);
    if(!decoded) {
        m_string_printf(error, "Compressed image malformed:\n%s", basis_error);
        return false;
    }
    out->width = image.width;
    out->height = image.height;
    switch(image.target) {
    case BASIS_TARGET_RGBA32:
        out->pixels = IMAGES_PIXELS_RGBA32;
        break;
    case BASIS_TARGET_BC7:
        out->pixels = IMAGES_PIXELS_BC7;
        break;
    case BASIS_TARGET_ASTC_6X6:
        out->pixels = IMAGES_PIXELS_ASTC_6X6;
        break;
    }
    out->frame_size = image.frame_size;
    out->count = image.count;
    out->frames = image.frames;
    out->durations = calloc(image.count, sizeof(float32_t));
    for(size_t i = 0; i < image.count; i++) {
        out->durations[i] = images_duration(image.durations_ms[i]);
    }
    free(image.durations_ms);
    return true;
}

void images_frames_free(images_frames_t* frames) {
    for(size_t i = 0; i < frames->count; i++) {
        free(frames->frames[i]);
    }
    free(frames->frames);
    free(frames->durations);
    *frames = (images_frames_t){};
}

void* images_compress(
    const images_frames_t* frames,
    tex_compress_t format,
    uint32_t threads,
    size_t* size,
    m_string_ptr error) {
    plat_assert(frames->pixels == IMAGES_PIXELS_RGBA32);
    plat_assert(format == TEX_COMPRESS_BC7 || format == TEX_COMPRESS_ASTC);
    uint32_t* durations = malloc(frames->count * sizeof(uint32_t));
    for(size_t i = 0; i < frames->count; i++) {
        durations[i] = (uint32_t)lroundf(frames->durations[i] * 1000.0f);
    }
    char basis_error[128];
    void* data = basis_encode(
        format == TEX_COMPRESS_BC7 ? BASIS_FORMAT_BC7 : BASIS_FORMAT_ASTC_6X6,
        (const uint8_t* const*)frames->frames,
        durations,
        (uint32_t)frames->count,
        frames->width,
        frames->height,
        threads,
        size,
        basis_error,
        sizeof(basis_error));
    free(durations);
    if(data == NULL) {
        m_string_printf(error, "Failed to compress this image:\n%s", basis_error);
    }
    return data;
}
