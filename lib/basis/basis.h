#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Supercompressed GPU textures in KTX2 files, a small C API over Basis Universal

typedef enum {
    // XUBC7
    BASIS_FORMAT_BC7,
    // XUASTC LDR 6x6
    BASIS_FORMAT_ASTC_6X6,
} basis_format_t;

// What the GPU gets
typedef enum {
    BASIS_TARGET_RGBA32,
    BASIS_TARGET_BC7,
    BASIS_TARGET_ASTC_6X6,
} basis_target_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    basis_target_t target;
    // Each tightly packed, rows of blocks for compressed targets
    uint8_t** frames;
    size_t frame_size;
    uint32_t* durations_ms;
    uint32_t count;
} basis_image_t;

// Thread safe, done once. Encoding does it, decoding only inits the transcoder part, which is
// faster but still takes a while, so it can be done ahead.
void basis_init(void);
void basis_transcoder_init(void);

// RGBA32 frames of the same size, tightly packed. Animated ones become texture array layers, with
// the durations in the key/value data. Lossless on top of the GPU format. Returns a malloc'd file
// or NULL with the error.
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
    size_t error_size);

// Picks the format it was made with if the GPU supports it, else one it can be transcoded to that
// is, else RGBA32. Up to max_frames frames, false with the error if it can't be read.
bool basis_decode(
    const void* data,
    size_t size,
    bool supports_bc7,
    bool supports_astc_6x6,
    uint32_t max_frames,
    basis_image_t* out,
    char* error,
    size_t error_size);
void basis_image_free(basis_image_t* image);

// Decodes one frame at a time when asked, data must outlive it
typedef struct basis_decoder_t basis_decoder_t;
// Like basis_decode(), NULL with the error if it can't be read
basis_decoder_t* basis_decoder_open(
    const void* data,
    size_t size,
    bool supports_bc7,
    bool supports_astc_6x6,
    uint32_t max_frames,
    char* error,
    size_t error_size);
// Everything but the frames, and how many were decoded so far
const basis_image_t* basis_decoder_info(const basis_decoder_t* decoder);
// The next frame, malloc'd. NULL at the end with an empty error, or with the error.
uint8_t* basis_decoder_next(
    basis_decoder_t* decoder,
    uint32_t* duration_ms,
    char* error,
    size_t error_size);
void basis_decoder_close(basis_decoder_t* decoder);

// Gets each frame as soon as it's transcoded and owns its pixels. info has everything but the
// frames, and counts the ones before this. False stops decoding.
typedef bool (
    *basis_frame_cb_t)(void* ctx, const basis_image_t* info, uint8_t* pixels, uint32_t duration_ms);
// Like basis_decode(), one frame at a time
bool basis_decode_stream(
    const void* data,
    size_t size,
    bool supports_bc7,
    bool supports_astc_6x6,
    uint32_t max_frames,
    basis_frame_cb_t frame,
    void* ctx,
    char* error,
    size_t error_size);

// Blocks of a BC7 or ASTC 6x6 texture, in rows, to tightly packed RGBA32 pixels. ASTC is decoded
// as linear like the UNORM texture formats.
bool basis_unpack(
    basis_target_t format,
    const uint8_t* blocks,
    uint32_t width,
    uint32_t height,
    uint8_t* rgba);

// Zstandard as bundled with Basis Universal. Returns a malloc'd buffer or NULL with the error.
void* basis_zstd_decompress(
    const void* data,
    size_t size,
    size_t* out_size,
    char* error,
    size_t error_size);

#ifdef __cplusplus
}
#endif
