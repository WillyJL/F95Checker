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

static bool images_frames_push_surface(
    images_frames_t* out,
    const images_stream_t* stream,
    SDL_Surface* surface,
    int64_t duration_ms,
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
    if(frame == NULL || (out->count > 0 && ((uint32_t)frame->w != out->width ||
                                            (uint32_t)frame->h != out->height))) {
        m_string_printf(error, "Can't convert the image: %s", SDL_GetError());
        SDL_DestroySurface(frame);
        return false;
    }
    if(out->count == 0) {
        out->width = (uint32_t)frame->w;
        out->height = (uint32_t)frame->h;
        out->pixels = IMAGES_PIXELS_RGBA32;
        out->frame_size = (size_t)out->width * out->height * 4;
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
    return images_frames_push(out, stream, pixels, images_duration(duration_ms), error);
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

bool images_decode(
    const char* path,
    bool animated,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error) {
    *out = (images_frames_t){};
    SDL_IOStream* io = images_guard_open(path);
    if(io == NULL) {
        m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
        return false;
    }
    const char* type = images_animation_type(io);
    bool ok;
    if(type == NULL) {
        SDL_Surface* surface = IMG_Load_IO(io, true);
        if(surface == NULL) {
            m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
            return false;
        }
        ok = images_frames_push_surface(out, stream, surface, 0, error);
        SDL_DestroySurface(surface);
    } else {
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
        IMG_AnimationDecoder* decoder = IMG_CreateAnimationDecoderWithProperties(props);
        SDL_DestroyProperties(props);
        if(decoder == NULL) {
            m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
            return false;
        }
        ok = true;
        while(ok && (animated || out->count == 0)) {
            SDL_Surface* frame;
            Uint64 duration;
            if(!IMG_GetAnimationDecoderFrame(decoder, &frame, &duration)) {
                if(IMG_GetAnimationDecoderStatus(decoder) == IMG_DECODER_STATUS_FAILED) {
                    m_string_printf(error, "Can't decode the image: %s", SDL_GetError());
                    ok = false;
                }
                break;
            }
            ok = images_frames_push_surface(out, stream, frame, (int64_t)duration, error);
            SDL_DestroySurface(frame);
        }
        IMG_CloseAnimationDecoder(decoder);
        if(ok && out->count == 0) {
            m_string_set_cstr(error, "Can't decode the image: Animation didn't contain any frames");
            ok = false;
        }
    }
    if(!ok) images_frames_free(out);
    return ok;
}

typedef struct {
    images_frames_t* out;
    const images_stream_t* stream;
    m_string_ptr error;
    bool stopped;
} images_basis_ctx_t;

static bool images_basis_frame(
    void* ctx,
    const basis_image_t* info,
    uint8_t* pixels,
    uint32_t duration_ms) {
    images_basis_ctx_t* basis = ctx;
    images_frames_t* out = basis->out;
    out->width = info->width;
    out->height = info->height;
    switch(info->target) {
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
    out->frame_size = info->frame_size;
    basis->stopped = !images_frames_push(
        out,
        basis->stream,
        pixels,
        images_duration(duration_ms),
        basis->error);
    return !basis->stopped;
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
    *out = (images_frames_t){};
    size_t size;
    void* data = SDL_LoadFile(path, &size);
    if(data == NULL) {
        m_string_printf(error, "Can't read the image: %s", SDL_GetError());
        return false;
    }
    images_basis_ctx_t ctx = {.out = out, .stream = stream, .error = error};
    char basis_error[128];
    const bool decoded = basis_decode_stream(
        data,
        size,
        gpu.bc7,
        gpu.astc_6x6,
        animated ? 0 : 1,
        images_basis_frame,
        &ctx,
        basis_error,
        sizeof(basis_error));
    SDL_free(data);
    if(!decoded) {
        if(!ctx.stopped) {
            m_string_printf(error, "Compressed image malformed:\n%s", basis_error);
        }
        images_frames_free(out);
        return false;
    }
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
    images_gpu_formats_t gpu,
    const images_stream_t* stream,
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
    const uint32_t array_size = MAX(images_ktx_u32(ktx, 48), 1);
    const size_t blocks_size = (size_t)((out->width + block_size - 1) / block_size) *
                               ((out->height + block_size - 1) / block_size) * 16;
    // For GPUs without the format
    const bool unpack = !(pixels == IMAGES_PIXELS_BC7 && gpu.bc7) &&
                        !(pixels == IMAGES_PIXELS_ASTC_6X6 && gpu.astc_6x6);
    out->pixels = unpack ? IMAGES_PIXELS_RGBA32 : pixels;
    out->frame_size = unpack ? (size_t)out->width * out->height * 4 : blocks_size;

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
    size_t pos = IMAGES_KTX_HEADER_SIZE + kv_size;
    while(out->count < count && pos + 4 <= ktx->size) {
        const size_t size = images_ktx_u32(ktx, pos);
        pos += 4;
        if(size != blocks_size || pos + size > ktx->size) {
            m_string_set_cstr(error, "KTX malformed:\nWrong texture size");
            return false;
        }
        uint8_t* frame = malloc(out->frame_size);
        if(!unpack) {
            memcpy(frame, ktx->data + pos, size);
        } else if(!basis_unpack(
                      pixels == IMAGES_PIXELS_BC7 ? BASIS_TARGET_BC7 : BASIS_TARGET_ASTC_6X6,
                      ktx->data + pos,
                      out->width,
                      out->height,
                      frame)) {
            free(frame);
            m_string_set_cstr(error, "KTX malformed:\nInvalid texture blocks");
            return false;
        }
        pos += size;
        uint32_t duration = 0;
        if(out->count < durations_count) {
            memcpy(&duration, &durations[out->count], 4);
            duration = ktx->swap ? SDL_Swap32(duration) : duration;
        }
        if(!images_frames_push(out, stream, frame, images_duration(duration), error)) return false;
    }
    if(out->count == 0) {
        m_string_set_cstr(error, "KTX malformed:\nNo textures");
        return false;
    }
    return true;
}

bool images_decode_python_cache(
    const char* path,
    bool animated,
    images_gpu_formats_t gpu,
    const images_stream_t* stream,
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
    const bool ok = images_ktx_parse(&ktx, animated, gpu, stream, out, error);
    free(ktx_data);
    if(!ok) images_frames_free(out);
    return ok;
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
