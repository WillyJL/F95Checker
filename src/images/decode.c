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

#define IMAGES_KTX_HEADER_SIZE   64
#define IMAGES_KTX_ENDIANNESS    0x04030201
#define IMAGES_GL_BC7            0x8E8C
#define IMAGES_GL_ASTC_6X6       0x93B4
#define IMAGES_KTX_DURATIONS_KEY "durationsms"

typedef struct {
    const uint8_t* data;
    size_t size;
    bool swap;
} images_ktx_t;

// 0 past the end
static uint32_t images_ktx_u32(const images_ktx_t* ktx, size_t offset) {
    if(offset + 4 > ktx->size) return 0;
    uint32_t value;
    memcpy(&value, ktx->data + offset, 4);
    return ktx->swap ? SDL_Swap32(value) : value;
}

// Like Python's _load_ktx_zst()
static bool images_ktx_parse(
    const images_ktx_t* ktx,
    bool animated,
    images_frames_t* out,
    m_string_ptr error) {
    static const uint8_t magic[] =
        {0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, '\r', '\n', 0x1A, '\n'};
    if(ktx->size < IMAGES_KTX_HEADER_SIZE || memcmp(ktx->data, magic, sizeof(magic)) != 0) {
        m_string_set_cstr(error, "KTX malformed:\nWrong KTX magic");
        return false;
    }
    const uint32_t gl_type = images_ktx_u32(ktx, 16);
    const uint32_t gl_type_size = images_ktx_u32(ktx, 20);
    const uint32_t gl_format = images_ktx_u32(ktx, 24);
    const uint32_t gl_internal_format = images_ktx_u32(ktx, 28);
    if(gl_type != 0 || gl_type_size != 1 || gl_format != 0) {
        m_string_set_cstr(
            error,
            "KTX malformed:\nUncompressed texture, only ASTC (6x6) and BC7 supported");
        return false;
    }
    uint32_t block_size;
    if(gl_internal_format == IMAGES_GL_BC7) {
        out->pixels = IMAGES_PIXELS_BC7;
        block_size = 4;
    } else if(gl_internal_format == IMAGES_GL_ASTC_6X6) {
        out->pixels = IMAGES_PIXELS_ASTC_6X6;
        block_size = 6;
    } else {
        m_string_set_cstr(
            error,
            "KTX malformed:\nUnknown format, only ASTC (6x6) and BC7 supported");
        return false;
    }
    out->width = images_ktx_u32(ktx, 36);
    out->height = images_ktx_u32(ktx, 40);
    if(out->width == 0 || out->height == 0 || out->width > 65536 || out->height > 65536 ||
       images_ktx_u32(ktx, 44) != 0 || images_ktx_u32(ktx, 52) != 1 ||
       images_ktx_u32(ktx, 56) != 1) {
        m_string_set_cstr(error, "KTX malformed:\nOnly non-mipmapped 2D textures supported");
        return false;
    }
    const uint32_t array_size = MAX(images_ktx_u32(ktx, 48), 1);
    out->frame_size = (size_t)((out->width + block_size - 1) / block_size) *
                      ((out->height + block_size - 1) / block_size) * 16;

    // Durations are in the key/value data like Python writes them, each pair padded to 4 bytes
    const size_t kv_size = images_ktx_u32(ktx, 60);
    const uint32_t* durations = NULL;
    size_t durations_count = 0;
    for(size_t pos = IMAGES_KTX_HEADER_SIZE; pos + 4 <= IMAGES_KTX_HEADER_SIZE + kv_size;) {
        const size_t pair_size = images_ktx_u32(ktx, pos);
        const size_t key_size = sizeof(IMAGES_KTX_DURATIONS_KEY);
        if(pos + 4 + pair_size > ktx->size) break;
        if(pair_size >= key_size &&
           memcmp(ktx->data + pos + 4, IMAGES_KTX_DURATIONS_KEY, key_size) == 0) {
            durations = (const uint32_t*)(ktx->data + pos + 4 + key_size);
            durations_count = (pair_size - key_size) / 4;
        }
        pos += 4 + ((pair_size + 3) & ~(size_t)3);
    }

    const size_t count = animated ? array_size : 1;
    out->frames = calloc(count, sizeof(uint8_t*));
    out->durations = calloc(count, sizeof(float32_t));
    size_t pos = IMAGES_KTX_HEADER_SIZE + kv_size;
    while(out->count < count && pos + 4 <= ktx->size) {
        const size_t size = images_ktx_u32(ktx, pos);
        pos += 4;
        if(size != out->frame_size || pos + size > ktx->size) {
            m_string_set_cstr(error, "KTX malformed:\nWrong texture size");
            images_frames_free(out);
            return false;
        }
        out->frames[out->count] = malloc(size);
        memcpy(out->frames[out->count], ktx->data + pos, size);
        pos += size;
        uint32_t duration = 0;
        if(out->count < durations_count) {
            memcpy(&duration, &durations[out->count], 4);
            duration = ktx->swap ? SDL_Swap32(duration) : duration;
        }
        out->durations[out->count] = images_duration(duration);
        out->count++;
    }
    if(out->count == 0) {
        m_string_set_cstr(error, "KTX malformed:\nNo textures");
        images_frames_free(out);
        return false;
    }
    return true;
}

// For GPUs without the format
static bool images_unpack(images_frames_t* frames, m_string_ptr error) {
    const size_t frame_size = (size_t)frames->width * frames->height * 4;
    for(size_t i = 0; i < frames->count; i++) {
        uint8_t* rgba = malloc(frame_size);
        if(!basis_unpack(
               frames->pixels == IMAGES_PIXELS_BC7 ? BASIS_TARGET_BC7 : BASIS_TARGET_ASTC_6X6,
               frames->frames[i],
               frames->width,
               frames->height,
               rgba)) {
            free(rgba);
            m_string_set_cstr(error, "KTX malformed:\nInvalid texture blocks");
            return false;
        }
        free(frames->frames[i]);
        frames->frames[i] = rgba;
    }
    frames->pixels = IMAGES_PIXELS_RGBA32;
    frames->frame_size = frame_size;
    return true;
}

bool images_decode_python_cache(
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
    char zstd_error[128];
    size_t ktx_size;
    void* ktx_data = basis_zstd_decompress(data, size, &ktx_size, zstd_error, sizeof(zstd_error));
    SDL_free(data);
    if(ktx_data == NULL) {
        m_string_printf(error, "KTX malformed:\nCan't decompress it: %s", zstd_error);
        return false;
    }
    images_ktx_t ktx = {.data = ktx_data, .size = ktx_size};
    ktx.swap = images_ktx_u32(&ktx, 12) != IMAGES_KTX_ENDIANNESS;
    bool ok = images_ktx_parse(&ktx, animated, out, error);
    free(ktx_data);
    const bool supported = (out->pixels == IMAGES_PIXELS_BC7 && gpu.bc7) ||
                           (out->pixels == IMAGES_PIXELS_ASTC_6X6 && gpu.astc_6x6);
    if(ok && !supported && !images_unpack(out, error)) {
        images_frames_free(out);
        ok = false;
    }
    return ok;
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
