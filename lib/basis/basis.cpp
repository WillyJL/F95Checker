#include "basis.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#include "basisu/encoder/basisu_comp.h"
#include "basisu/encoder/basisu_gpu_texture.h"
#include "basisu/transcoder/basisu_transcoder.h"
#include "basisu/zstd/zstd.h"

#define BASIS_DURATIONS_KEY "durationsms"

void basis_transcoder_init(void) {
    static std::once_flag once;
    std::call_once(once, [] { basist::basisu_transcoder_init(); });
}

void basis_init(void) {
    static std::once_flag once;
    std::call_once(once, [] { basisu::basisu_encoder_init(); });
    basis_transcoder_init();
}

static basist::basis_tex_format basis_tex_format(basis_format_t format) {
    switch(format) {
    case BASIS_FORMAT_BC7:
        return basist::basis_tex_format::cXUBC7;
    case BASIS_FORMAT_ASTC_6X6:
        return basist::basis_tex_format::cXUASTC_LDR_6x6;
    }
    return basist::basis_tex_format::cXUBC7;
}

void* basis_encode(
    basis_format_t format,
    const uint8_t* const* frames,
    const uint32_t* durations_ms,
    uint32_t count,
    uint32_t width,
    uint32_t height,
    uint32_t threads,
    size_t* size,
    char* error,
    size_t error_size) {
    basis_init();
    if(count == 0 || width == 0 || height == 0) {
        snprintf(error, error_size, "Empty image");
        return nullptr;
    }

    basisu::basis_compressor_params params;
    // Quality 100 is lossless on top of the GPU format, the cache can be the only copy
    params.set_format_mode_and_quality_effort(basis_tex_format(format), 100);
    params.set_srgb_options(true);
    params.m_mip_gen = false;
    params.m_status_output = false;
    params.m_create_ktx2_file = true;
    params.m_tex_type = count > 1 ? basist::cBASISTexType2DArray : basist::cBASISTexType2D;
    for(uint32_t i = 0; i < count; i++) {
        params.m_source_images.push_back(basisu::image(frames[i], width, height, 4));
    }
    if(count > 1) {
        std::string durations;
        for(uint32_t i = 0; i < count; i++) {
            if(i > 0) durations += ",";
            durations += std::to_string(durations_ms[i]);
        }
        basist::add_key_value(params.m_key_values, BASIS_DURATIONS_KEY, durations);
    }

    // Counts the calling thread
    basisu::job_pool pool(threads > 0 ? threads : 1);
    params.m_pJob_pool = &pool;
    params.m_multithreading = threads > 1;

    basisu::basis_compressor compressor;
    if(!compressor.init(params)) {
        snprintf(error, error_size, "Can't start compressing");
        return nullptr;
    }
    const basisu::basis_compressor::error_code result = compressor.process();
    if(result != basisu::basis_compressor::cECSuccess) {
        snprintf(error, error_size, "Compressing failed with error %d", (int)result);
        return nullptr;
    }
    const basisu::uint8_vec& file = compressor.get_output_ktx2_file();
    void* out = malloc(file.size());
    memcpy(out, file.data(), file.size());
    *size = file.size();
    return out;
}

static basist::transcoder_texture_format basis_transcoder_format(basis_target_t target) {
    switch(target) {
    case BASIS_TARGET_RGBA32:
        return basist::transcoder_texture_format::cTFRGBA32;
    case BASIS_TARGET_BC7:
        return basist::transcoder_texture_format::cTFBC7_RGBA;
    case BASIS_TARGET_ASTC_6X6:
        return basist::transcoder_texture_format::cTFASTC_LDR_6x6_RGBA;
    }
    return basist::transcoder_texture_format::cTFRGBA32;
}

static basis_target_t basis_pick_target(
    basist::basis_tex_format format,
    bool supports_bc7,
    bool supports_astc_6x6) {
    const basis_target_t preferred[] = {
        format == basist::basis_tex_format::cXUASTC_LDR_6x6 ? BASIS_TARGET_ASTC_6X6 :
                                                              BASIS_TARGET_BC7,
        BASIS_TARGET_BC7,
        BASIS_TARGET_ASTC_6X6,
    };
    for(basis_target_t target : preferred) {
        const bool supported = (target == BASIS_TARGET_BC7 && supports_bc7) ||
                               (target == BASIS_TARGET_ASTC_6X6 && supports_astc_6x6);
        if(supported &&
           basist::basis_is_format_supported(basis_transcoder_format(target), format)) {
            return target;
        }
    }
    return BASIS_TARGET_RGBA32;
}

void basis_image_free(basis_image_t* image) {
    for(uint32_t i = 0; i < image->count; i++) {
        free(image->frames[i]);
    }
    free(image->frames);
    free(image->durations_ms);
    *image = {};
}

struct basis_decoder_t {
    basist::ktx2_transcoder transcoder;
    basis_image_t info;
    basist::transcoder_texture_format target_format;
    uint32_t units;
    uint32_t count;
    const char* next_duration;
};

basis_decoder_t* basis_decoder_open(
    const void* data,
    size_t size,
    bool supports_bc7,
    bool supports_astc_6x6,
    uint32_t max_frames,
    char* error,
    size_t error_size) {
    basis_transcoder_init();
    basis_decoder_t* decoder = new basis_decoder_t();
    basist::ktx2_transcoder& transcoder = decoder->transcoder;
    if(size > UINT32_MAX || !transcoder.init(data, (uint32_t)size)) {
        snprintf(error, error_size, "Not a valid KTX2 file");
        delete decoder;
        return nullptr;
    }
    const basist::basis_tex_format format = transcoder.get_basis_tex_format();
    if(format != basist::basis_tex_format::cXUBC7 &&
       format != basist::basis_tex_format::cXUASTC_LDR_6x6) {
        snprintf(error, error_size, "Unknown texture format %u", (unsigned)format);
        delete decoder;
        return nullptr;
    }
    if(transcoder.get_faces() != 1 || transcoder.get_levels() < 1) {
        snprintf(error, error_size, "Unsupported texture layout");
        delete decoder;
        return nullptr;
    }
    if(!transcoder.start_transcoding()) {
        snprintf(error, error_size, "Can't start transcoding");
        delete decoder;
        return nullptr;
    }

    const basis_target_t target = basis_pick_target(format, supports_bc7, supports_astc_6x6);
    decoder->target_format = basis_transcoder_format(target);
    const uint32_t width = transcoder.get_width();
    const uint32_t height = transcoder.get_height();
    decoder->count = transcoder.get_layers() > 0 ? transcoder.get_layers() : 1;
    if(max_frames > 0 && decoder->count > max_frames) decoder->count = max_frames;
    const uint32_t frame_size = basist::basis_compute_transcoded_image_size_in_bytes(
        decoder->target_format,
        width,
        height);
    decoder->units = target == BASIS_TARGET_RGBA32 ?
                         width * height :
                         frame_size /
                             basist::basis_get_bytes_per_block_or_pixel(decoder->target_format);
    decoder->info.width = width;
    decoder->info.height = height;
    decoder->info.target = target;
    decoder->info.frame_size = frame_size;
    const basisu::uint8_vec* durations = transcoder.find_key(BASIS_DURATIONS_KEY);
    decoder->next_duration = durations != nullptr ? (const char*)durations->data() : nullptr;
    return decoder;
}

const basis_image_t* basis_decoder_info(const basis_decoder_t* decoder) {
    return &decoder->info;
}

uint8_t* basis_decoder_next(
    basis_decoder_t* decoder,
    uint32_t* duration_ms,
    char* error,
    size_t error_size) {
    if(error_size > 0) error[0] = '\0';
    const uint32_t i = decoder->info.count;
    if(i >= decoder->count) return nullptr;
    *duration_ms = 0;
    const char* next = decoder->next_duration;
    if(next != nullptr && *next != '\0') {
        char* end;
        *duration_ms = (uint32_t)strtoul(next, &end, 10);
        decoder->next_duration = *end == ',' ? end + 1 : end;
    }
    uint8_t* pixels = (uint8_t*)malloc(decoder->info.frame_size);
    if(!decoder->transcoder
            .transcode_image_level(0, i, 0, pixels, decoder->units, decoder->target_format)) {
        free(pixels);
        snprintf(error, error_size, "Can't transcode frame %u", (unsigned)i);
        return nullptr;
    }
    decoder->info.count = i + 1;
    return pixels;
}

void basis_decoder_close(basis_decoder_t* decoder) {
    delete decoder;
}

bool basis_decode_stream(
    const void* data,
    size_t size,
    bool supports_bc7,
    bool supports_astc_6x6,
    uint32_t max_frames,
    basis_frame_cb_t frame,
    void* ctx,
    char* error,
    size_t error_size) {
    basis_decoder_t* decoder = basis_decoder_open(
        data,
        size,
        supports_bc7,
        supports_astc_6x6,
        max_frames,
        error,
        error_size);
    if(decoder == nullptr) return false;
    bool ok = true;
    while(ok) {
        const basis_image_t info = decoder->info;
        uint32_t duration;
        uint8_t* pixels = basis_decoder_next(decoder, &duration, error, error_size);
        if(pixels == nullptr) {
            ok = error_size == 0 || error[0] == '\0';
            break;
        }
        if(!frame(ctx, &info, pixels, duration)) {
            snprintf(error, error_size, "Stopped");
            ok = false;
        }
    }
    basis_decoder_close(decoder);
    return ok;
}

static bool basis_decode_collect(
    void* ctx,
    const basis_image_t* info,
    uint8_t* pixels,
    uint32_t duration_ms) {
    basis_image_t* out = (basis_image_t*)ctx;
    out->width = info->width;
    out->height = info->height;
    out->target = info->target;
    out->frame_size = info->frame_size;
    out->frames = (uint8_t**)realloc(out->frames, (out->count + 1) * sizeof(uint8_t*));
    out->durations_ms = (uint32_t*)realloc(out->durations_ms, (out->count + 1) * sizeof(uint32_t));
    out->frames[out->count] = pixels;
    out->durations_ms[out->count] = duration_ms;
    out->count++;
    return true;
}

bool basis_decode(
    const void* data,
    size_t size,
    bool supports_bc7,
    bool supports_astc_6x6,
    uint32_t max_frames,
    basis_image_t* out,
    char* error,
    size_t error_size) {
    *out = {};
    if(!basis_decode_stream(
           data,
           size,
           supports_bc7,
           supports_astc_6x6,
           max_frames,
           basis_decode_collect,
           out,
           error,
           error_size)) {
        basis_image_free(out);
        return false;
    }
    return true;
}

bool basis_unpack(
    basis_target_t format,
    const uint8_t* blocks,
    uint32_t width,
    uint32_t height,
    uint8_t* rgba) {
    basisu::texture_format texture_format;
    uint32_t block_size;
    switch(format) {
    case BASIS_TARGET_BC7:
        texture_format = basisu::texture_format::cBC7;
        block_size = 4;
        break;
    case BASIS_TARGET_ASTC_6X6:
        texture_format = basisu::texture_format::cASTC_LDR_6x6;
        block_size = 6;
        break;
    default:
        return false;
    }
    const uint32_t blocks_x = (width + block_size - 1) / block_size;
    const uint32_t blocks_y = (height + block_size - 1) / block_size;
    basisu::color_rgba pixels[6 * 6];
    for(uint32_t by = 0; by < blocks_y; by++) {
        for(uint32_t bx = 0; bx < blocks_x; bx++) {
            // Basis reads blocks as structs, so they can't be at any offset in a file
            alignas(16) uint8_t block[16];
            memcpy(block, blocks + ((size_t)by * blocks_x + bx) * 16, sizeof(block));
            if(!basisu::unpack_block(texture_format, block, pixels, false)) return false;
            for(uint32_t y = 0; y < block_size && by * block_size + y < height; y++) {
                for(uint32_t x = 0; x < block_size && bx * block_size + x < width; x++) {
                    const basisu::color_rgba& pixel = pixels[y * block_size + x];
                    uint8_t* out = rgba +
                                   (((size_t)by * block_size + y) * width + bx * block_size + x) *
                                       4;
                    out[0] = pixel.r;
                    out[1] = pixel.g;
                    out[2] = pixel.b;
                    out[3] = pixel.a;
                }
            }
        }
    }
    return true;
}

void* basis_zstd_decompress(
    const void* data,
    size_t size,
    size_t* out_size,
    char* error,
    size_t error_size) {
    ZSTD_DCtx* ctx = ZSTD_createDCtx();
    if(ctx == nullptr) {
        snprintf(error, error_size, "Out of memory");
        return nullptr;
    }
    // Streamed, since the content size isn't always in the header
    size_t capacity = std::max<size_t>(size * 4, 4096);
    uint8_t* out = static_cast<uint8_t*>(malloc(capacity));
    ZSTD_inBuffer in = {data, size, 0};
    ZSTD_outBuffer buffer = {out, capacity, 0};
    size_t remaining = 1;
    while(remaining != 0) {
        if(buffer.pos == buffer.size) {
            capacity *= 2;
            out = static_cast<uint8_t*>(realloc(out, capacity));
            buffer.dst = out;
            buffer.size = capacity;
        }
        remaining = ZSTD_decompressStream(ctx, &buffer, &in);
        if(ZSTD_isError(remaining)) {
            snprintf(error, error_size, "%s", ZSTD_getErrorName(remaining));
            break;
        }
        if(remaining != 0 && in.pos == in.size && buffer.pos < buffer.size) {
            snprintf(error, error_size, "Truncated data");
            remaining = static_cast<size_t>(-1);
            break;
        }
    }
    ZSTD_freeDCtx(ctx);
    if(remaining != 0) {
        free(out);
        return nullptr;
    }
    *out_size = buffer.pos;
    return out;
}
