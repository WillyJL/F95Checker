#include "decode.h"

#include <avif/avif.h>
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

struct images_decoder_t {
    images_source_t source;
    // Frames left to decode before stopping, the first only unless animated
    size_t max;
    // Without the frames
    images_frames_t info;
    // Still originals, decoded by the first next
    SDL_IOStream* still;
    IMG_AnimationDecoder* animation;
    // Basis caches
    void* data;
    basis_decoder_t* basis;
    // Python caches
    images_ktx_t ktx;
    images_pixels_t ktx_pixels;
    size_t ktx_pos;
    size_t ktx_blocks_size;
    bool ktx_unpack;
    const uint32_t* ktx_durations;
    size_t ktx_durations_count;
    size_t ktx_count;
};

// To tightly packed RGBA32, NULL with the error if it can't be converted or the size changed
static uint8_t* images_surface_pixels(
    images_frames_t* info,
    SDL_Surface* surface,
    m_string_ptr error) {
    // Like Python, SDR colors are used as sRGB whatever the file is tagged with. SDL_image tags AVIF
    // frames with their CICP, which converting to RGBA32 would treat as a different colorspace:
    // other transfers get brightened, and even sRGB with a YUV matrix takes the 4x slower float blit
    const SDL_TransferCharacteristics transfer = SDL_COLORSPACETRANSFER(
        SDL_GetSurfaceColorspace(surface));
    if(transfer != SDL_TRANSFER_CHARACTERISTICS_PQ &&
       transfer != SDL_TRANSFER_CHARACTERISTICS_HLG) {
        SDL_SetSurfaceColorspace(surface, SDL_COLORSPACE_SRGB);
    }
    SDL_Surface* frame = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    if(frame == NULL || (info->count > 0 && ((uint32_t)frame->w != info->width ||
                                             (uint32_t)frame->h != info->height))) {
        m_string_printf(error, "Can't convert the image: %s", SDL_GetError());
        SDL_DestroySurface(frame);
        return NULL;
    }
    if(info->count == 0) {
        info->width = (uint32_t)frame->w;
        info->height = (uint32_t)frame->h;
        info->pixels = IMAGES_PIXELS_RGBA32;
        info->frame_size = (size_t)info->width * info->height * 4;
    }
    const size_t row = (size_t)info->width * 4;
    uint8_t* pixels = malloc(info->frame_size);
    for(uint32_t y = 0; y < info->height; y++) {
        memcpy(
            pixels + y * row,
            (const uint8_t*)frame->pixels + (size_t)y * (size_t)frame->pitch,
            row);
    }
    SDL_DestroySurface(frame);
    return pixels;
}

// The animation decoder for the type, detected like IMG_LoadAnimation_IO(), NULL for still images
static const char* images_animation_type(SDL_IOStream* stream) {
    static const struct {
        const char* type;
        bool (*is)(SDL_IOStream*);
    } types[] = {
        {"gif", IMG_isGIF},
        {"webp", IMG_isWEBP},
        {"apng", IMG_isPNG},
        {"avifs", IMG_isAVIF},
        {"ani", IMG_isANI},
    };
    for(size_t i = 0; i < ARRAY_LEN(types); i++) {
        if(types[i].is(stream)) return types[i].type;
    }
    return NULL;
}

static bool images_decoder_open_original(
    images_decoder_t* decoder,
    const char* path,
    m_string_ptr error) {
    SDL_IOStream* io = images_guard_open(path);
    if(io == NULL) {
        m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
        return false;
    }
    const char* type = images_animation_type(io);
    if(type == NULL) {
        decoder->still = io;
        return true;
    }
    // One frame at a time, so they can be shown while the rest is decoded like Python. Several
    // images decode at once, AV1 doesn't need more than a thread each to play in real time.
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, IMG_PROP_ANIMATION_DECODER_CREATE_IOSTREAM_POINTER, io);
    SDL_SetBooleanProperty(
        props,
        IMG_PROP_ANIMATION_DECODER_CREATE_IOSTREAM_AUTOCLOSE_BOOLEAN,
        true);
    SDL_SetStringProperty(props, IMG_PROP_ANIMATION_DECODER_CREATE_TYPE_STRING, type);
    SDL_SetNumberProperty(props, IMG_PROP_ANIMATION_DECODER_CREATE_AVIF_MAX_THREADS_NUMBER, 1);
    decoder->animation = IMG_CreateAnimationDecoderWithProperties(props);
    SDL_DestroyProperties(props);
    if(decoder->animation == NULL) {
        m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
        return false;
    }
    return true;
}

static uint8_t* images_decoder_next_original(
    images_decoder_t* decoder,
    float32_t* duration,
    m_string_ptr error) {
    if(decoder->still != NULL) {
        SDL_Surface* surface = IMG_Load_IO(decoder->still, true);
        decoder->still = NULL;
        if(surface == NULL) {
            m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
            return NULL;
        }
        uint8_t* pixels = images_surface_pixels(&decoder->info, surface, error);
        SDL_DestroySurface(surface);
        *duration = images_duration(0);
        return pixels;
    }
    if(decoder->animation == NULL) return NULL;
    SDL_Surface* frame;
    Uint64 duration_ms;
    if(!IMG_GetAnimationDecoderFrame(decoder->animation, &frame, &duration_ms)) {
        if(IMG_GetAnimationDecoderStatus(decoder->animation) == IMG_DECODER_STATUS_FAILED) {
            m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
        } else if(decoder->info.count == 0) {
            m_string_set_cstr(error, "Can't decode the image: Animation didn't contain any frames");
        }
        return NULL;
    }
    uint8_t* pixels = images_surface_pixels(&decoder->info, frame, error);
    SDL_DestroySurface(frame);
    *duration = images_duration((int64_t)duration_ms);
    return pixels;
}

static bool images_decoder_open_cache(
    images_decoder_t* decoder,
    const char* path,
    images_gpu_formats_t gpu,
    m_string_ptr error) {
    size_t size;
    decoder->data = SDL_LoadFile(path, &size);
    if(decoder->data == NULL) {
        m_string_printf(error, "Can't read the image: %s", SDL_GetError());
        return false;
    }
    char basis_error[128];
    decoder->basis = basis_decoder_open(
        decoder->data,
        size,
        gpu.bc7,
        gpu.astc_6x6,
        0,
        basis_error,
        sizeof(basis_error));
    if(decoder->basis == NULL) {
        m_string_printf(error, "Compressed image malformed:\n%s", basis_error);
        return false;
    }
    const basis_image_t* info = basis_decoder_info(decoder->basis);
    decoder->info.width = info->width;
    decoder->info.height = info->height;
    switch(info->target) {
    case BASIS_TARGET_RGBA32:
        decoder->info.pixels = IMAGES_PIXELS_RGBA32;
        break;
    case BASIS_TARGET_BC7:
        decoder->info.pixels = IMAGES_PIXELS_BC7;
        break;
    case BASIS_TARGET_ASTC_6X6:
        decoder->info.pixels = IMAGES_PIXELS_ASTC_6X6;
        break;
    }
    decoder->info.frame_size = info->frame_size;
    return true;
}

static uint8_t* images_decoder_next_cache(
    images_decoder_t* decoder,
    float32_t* duration,
    m_string_ptr error) {
    char basis_error[128];
    uint32_t duration_ms;
    uint8_t* pixels = basis_decoder_next(
        decoder->basis,
        &duration_ms,
        basis_error,
        sizeof(basis_error));
    if(pixels == NULL) {
        if(basis_error[0] != '\0') {
            m_string_printf(error, "Compressed image malformed:\n%s", basis_error);
        }
        return NULL;
    }
    *duration = images_duration(duration_ms);
    return pixels;
}

// 0 past the end
static uint32_t images_ktx_u32(const images_ktx_t* ktx, size_t offset) {
    if(offset + 4 > ktx->size) return 0;
    uint32_t value;
    memcpy(&value, ktx->data + offset, 4);
    return ktx->swap ? SDL_Swap32(value) : value;
}

// Like Python's _load_ktx_zst()
static bool images_ktx_parse(
    images_decoder_t* decoder,
    images_gpu_formats_t gpu,
    m_string_ptr error) {
    const images_ktx_t* ktx = &decoder->ktx;
    images_frames_t* out = &decoder->info;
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
    images_pixels_t pixels;
    if(gl_internal_format == IMAGES_GL_BC7) {
        pixels = IMAGES_PIXELS_BC7;
        block_size = 4;
    } else if(gl_internal_format == IMAGES_GL_ASTC_6X6) {
        pixels = IMAGES_PIXELS_ASTC_6X6;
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
    decoder->ktx_count = MAX(images_ktx_u32(ktx, 48), 1);
    decoder->ktx_blocks_size = (size_t)((out->width + block_size - 1) / block_size) *
                               ((out->height + block_size - 1) / block_size) * 16;
    decoder->ktx_pixels = pixels;
    // For GPUs without the format
    decoder->ktx_unpack = !(pixels == IMAGES_PIXELS_BC7 && gpu.bc7) &&
                          !(pixels == IMAGES_PIXELS_ASTC_6X6 && gpu.astc_6x6);
    out->pixels = decoder->ktx_unpack ? IMAGES_PIXELS_RGBA32 : pixels;
    out->frame_size = decoder->ktx_unpack ? (size_t)out->width * out->height * 4 :
                                            decoder->ktx_blocks_size;

    // Durations are in the key/value data like Python writes them, each pair padded to 4 bytes
    const size_t kv_size = images_ktx_u32(ktx, 60);
    for(size_t pos = IMAGES_KTX_HEADER_SIZE; pos + 4 <= IMAGES_KTX_HEADER_SIZE + kv_size;) {
        const size_t pair_size = images_ktx_u32(ktx, pos);
        const size_t key_size = sizeof(IMAGES_KTX_DURATIONS_KEY);
        if(pos + 4 + pair_size > ktx->size) break;
        if(pair_size >= key_size &&
           memcmp(ktx->data + pos + 4, IMAGES_KTX_DURATIONS_KEY, key_size) == 0) {
            decoder->ktx_durations = (const uint32_t*)(ktx->data + pos + 4 + key_size);
            decoder->ktx_durations_count = (pair_size - key_size) / 4;
        }
        pos += 4 + ((pair_size + 3) & ~(size_t)3);
    }
    decoder->ktx_pos = IMAGES_KTX_HEADER_SIZE + kv_size;
    return true;
}

static bool images_decoder_open_python_cache(
    images_decoder_t* decoder,
    const char* path,
    images_gpu_formats_t gpu,
    m_string_ptr error) {
    size_t size;
    void* data = SDL_LoadFile(path, &size);
    if(data == NULL) {
        m_string_printf(error, "Can't read the image: %s", SDL_GetError());
        return false;
    }
    char zstd_error[128];
    size_t ktx_size;
    decoder->data = basis_zstd_decompress(data, size, &ktx_size, zstd_error, sizeof(zstd_error));
    SDL_free(data);
    if(decoder->data == NULL) {
        m_string_printf(error, "KTX malformed:\nCan't decompress it: %s", zstd_error);
        return false;
    }
    decoder->ktx = (images_ktx_t){.data = decoder->data, .size = ktx_size};
    decoder->ktx.swap = images_ktx_u32(&decoder->ktx, 12) != IMAGES_KTX_ENDIANNESS;
    return images_ktx_parse(decoder, gpu, error);
}

static uint8_t* images_decoder_next_python_cache(
    images_decoder_t* decoder,
    float32_t* duration,
    m_string_ptr error) {
    const images_ktx_t* ktx = &decoder->ktx;
    const images_frames_t* out = &decoder->info;
    if(out->count >= decoder->ktx_count || decoder->ktx_pos + 4 > ktx->size) {
        if(out->count == 0) {
            m_string_set_cstr(error, "KTX malformed:\nNo textures");
        }
        return NULL;
    }
    const size_t size = images_ktx_u32(ktx, decoder->ktx_pos);
    const size_t pos = decoder->ktx_pos + 4;
    if(size != decoder->ktx_blocks_size || pos + size > ktx->size) {
        m_string_set_cstr(error, "KTX malformed:\nWrong texture size");
        return NULL;
    }
    uint8_t* frame = malloc(out->frame_size);
    if(!decoder->ktx_unpack) {
        memcpy(frame, ktx->data + pos, size);
    } else if(!basis_unpack(
                  decoder->ktx_pixels == IMAGES_PIXELS_BC7 ? BASIS_TARGET_BC7 :
                                                             BASIS_TARGET_ASTC_6X6,
                  ktx->data + pos,
                  out->width,
                  out->height,
                  frame)) {
        free(frame);
        m_string_set_cstr(error, "KTX malformed:\nInvalid texture blocks");
        return NULL;
    }
    decoder->ktx_pos = pos + size;
    uint32_t duration_ms = 0;
    if(out->count < decoder->ktx_durations_count) {
        memcpy(&duration_ms, &decoder->ktx_durations[out->count], 4);
        duration_ms = ktx->swap ? SDL_Swap32(duration_ms) : duration_ms;
    }
    *duration = images_duration(duration_ms);
    return frame;
}

images_decoder_t* images_decoder_open(
    const char* path,
    images_source_t source,
    bool animated,
    images_gpu_formats_t gpu,
    m_string_ptr error) {
    images_decoder_t* decoder = malloc(sizeof(images_decoder_t));
    *decoder = (images_decoder_t){.source = source, .max = animated ? SIZE_MAX : 1};
    bool ok = false;
    switch(source) {
    case IMAGES_SOURCE_ORIGINAL:
        ok = images_decoder_open_original(decoder, path, error);
        break;
    case IMAGES_SOURCE_CACHE:
        ok = images_decoder_open_cache(decoder, path, gpu, error);
        break;
    case IMAGES_SOURCE_PYTHON_CACHE:
        ok = images_decoder_open_python_cache(decoder, path, gpu, error);
        break;
    }
    if(!ok) {
        images_decoder_close(decoder);
        return NULL;
    }
    return decoder;
}

const images_frames_t* images_decoder_info(const images_decoder_t* decoder) {
    return &decoder->info;
}

uint8_t* images_decoder_next(images_decoder_t* decoder, float32_t* duration, m_string_ptr error) {
    m_string_reset(error);
    if(decoder->info.count >= decoder->max) return NULL;
    uint8_t* pixels = NULL;
    switch(decoder->source) {
    case IMAGES_SOURCE_ORIGINAL:
        pixels = images_decoder_next_original(decoder, duration, error);
        break;
    case IMAGES_SOURCE_CACHE:
        pixels = images_decoder_next_cache(decoder, duration, error);
        break;
    case IMAGES_SOURCE_PYTHON_CACHE:
        pixels = images_decoder_next_python_cache(decoder, duration, error);
        break;
    }
    if(pixels != NULL) {
        decoder->info.count++;
    }
    return pixels;
}

void images_decoder_close(images_decoder_t* decoder) {
    if(decoder == NULL) return;
    if(decoder->still != NULL) {
        SDL_CloseIO(decoder->still);
    }
    if(decoder->animation != NULL) {
        IMG_CloseAnimationDecoder(decoder->animation);
    }
    if(decoder->basis != NULL) {
        basis_decoder_close(decoder->basis);
    }
    if(decoder->source == IMAGES_SOURCE_CACHE) {
        SDL_free(decoder->data);
    } else {
        free(decoder->data);
    }
    free(decoder);
}

// Takes the pixels, also when it fails
static bool images_frames_push(
    images_frames_t* out,
    const images_stream_t* stream,
    uint8_t* pixels,
    float32_t duration,
    m_string_ptr error) {
    if(stream != NULL) {
        if(!stream->func(stream->ctx, out, pixels, duration)) {
            m_string_set_cstr(error, "Stopped");
            return false;
        }
    } else {
        out->frames = realloc(out->frames, (out->count + 1) * sizeof(uint8_t*));
        out->durations = realloc(out->durations, (out->count + 1) * sizeof(float32_t));
        out->frames[out->count] = pixels;
        out->durations[out->count] = duration;
    }
    out->count++;
    return true;
}

static bool images_decode_all(
    const char* path,
    images_source_t source,
    bool animated,
    images_gpu_formats_t gpu,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error) {
    *out = (images_frames_t){};
    images_decoder_t* decoder = images_decoder_open(path, source, animated, gpu, error);
    if(decoder == NULL) return false;
    bool ok = true;
    while(ok) {
        float32_t duration;
        uint8_t* pixels = images_decoder_next(decoder, &duration, error);
        if(pixels == NULL) {
            ok = m_string_empty_p(error);
            break;
        }
        const images_frames_t* info = images_decoder_info(decoder);
        out->width = info->width;
        out->height = info->height;
        out->pixels = info->pixels;
        out->frame_size = info->frame_size;
        ok = images_frames_push(out, stream, pixels, duration, error);
    }
    images_decoder_close(decoder);
    if(!ok) images_frames_free(out);
    return ok;
}

bool images_decode(
    const char* path,
    bool animated,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error) {
    return images_decode_all(
        path,
        IMAGES_SOURCE_ORIGINAL,
        animated,
        (images_gpu_formats_t){},
        stream,
        out,
        error);
}

void images_decode_cache_init(void) {
    basis_transcoder_init();
}

bool images_decode_cache(
    const char* path,
    bool animated,
    images_gpu_formats_t gpu,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error) {
    return images_decode_all(path, IMAGES_SOURCE_CACHE, animated, gpu, stream, out, error);
}

bool images_decode_python_cache(
    const char* path,
    bool animated,
    images_gpu_formats_t gpu,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error) {
    return images_decode_all(path, IMAGES_SOURCE_PYTHON_CACHE, animated, gpu, stream, out, error);
}

void images_frames_free(images_frames_t* frames) {
    // Streamed ones were never kept
    for(size_t i = 0; frames->frames != NULL && i < frames->count; i++) {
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

static bool images_frames_opaque(const images_frames_t* frames) {
    const size_t pixels = (size_t)frames->width * frames->height;
    for(size_t i = 0; i < frames->count; i++) {
        for(size_t p = 0; p < pixels; p++) {
            if(frames->frames[i][p * 4 + 3] != 255) return false;
        }
    }
    return true;
}

void* images_compress_av1(
    const images_frames_t* frames,
    uint32_t threads,
    size_t* size,
    m_string_ptr error) {
    plat_assert(frames->pixels == IMAGES_PIXELS_RGBA32);
    const bool opaque = images_frames_opaque(frames);
    avifEncoder* encoder = avifEncoderCreate();
    encoder->codecChoice = AVIF_CODEC_CHOICE_SVT;
    // SVT-AV1 splits work in (size + 32) / 64 segments of 64x64 blocks with more than one thread,
    // zero when smaller than 32 pixels, then reads past its empty queues
    encoder->maxThreads = MIN(frames->width, frames->height) < 64 ? 1 : (int)threads;
    encoder->speed = IMAGES_AV1_PRESET;
    // Durations in ms, SDL_image reads them as such whatever the file says
    encoder->timescale = 1000;
    char crf[8];
    snprintf(crf, sizeof(crf), "%d", IMAGES_AV1_CRF);
    avifResult result = avifEncoderSetCodecSpecificOption(encoder, "crf", crf);
    const uint32_t flags = frames->count == 1 ? AVIF_ADD_IMAGE_FLAG_SINGLE :
                                                AVIF_ADD_IMAGE_FLAG_NONE;
    for(size_t i = 0; i < frames->count && result == AVIF_RESULT_OK; i++) {
        avifImage* image = avifImageCreate(
            frames->width,
            frames->height,
            8,
            AVIF_PIXEL_FORMAT_YUV420);
        // Tagged like the AVIFs F95zone serves
        image->colorPrimaries = AVIF_COLOR_PRIMARIES_BT709;
        image->transferCharacteristics = AVIF_TRANSFER_CHARACTERISTICS_SRGB;
        image->matrixCoefficients = AVIF_MATRIX_COEFFICIENTS_BT601;
        image->yuvRange = AVIF_RANGE_FULL;
        avifRGBImage rgb;
        avifRGBImageSetDefaults(&rgb, image);
        rgb.format = AVIF_RGB_FORMAT_RGBA;
        rgb.ignoreAlpha = opaque;
        rgb.pixels = frames->frames[i];
        rgb.rowBytes = frames->width * 4;
        result = avifImageRGBToYUV(image, &rgb);
        if(result == AVIF_RESULT_OK) {
            const long ms = MAX(lroundf(frames->durations[i] * 1000.0f), 1);
            result = avifEncoderAddImage(encoder, image, (uint64_t)ms, flags);
        }
        avifImageDestroy(image);
    }
    avifRWData out = AVIF_DATA_EMPTY;
    if(result == AVIF_RESULT_OK) {
        result = avifEncoderFinish(encoder, &out);
    }
    void* data = NULL;
    if(result == AVIF_RESULT_OK) {
        data = malloc(out.size);
        memcpy(data, out.data, out.size);
        *size = out.size;
    } else {
        m_string_printf(
            error,
            "Failed to compress this image:\n%s%s%s",
            avifResultToString(result),
            encoder->diag.error[0] != '\0' ? ": " : "",
            encoder->diag.error);
    }
    avifRWDataFree(&out);
    avifEncoderDestroy(encoder);
    return data;
}
