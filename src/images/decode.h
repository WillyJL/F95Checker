#pragma once

#include <plat/plat.h>

#include "settings/types.h"

typedef enum : uint8_t {
    IMAGES_PIXELS_RGBA32,
    IMAGES_PIXELS_BC7,
    IMAGES_PIXELS_ASTC_6X6,
} images_pixels_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    images_pixels_t pixels;
    // Each tightly packed, rows of blocks for compressed pixels
    uint8_t** frames;
    size_t frame_size;
    // In seconds
    float32_t* durations;
    size_t count;
} images_frames_t;

// Pixel formats the GPU can use besides RGBA32
typedef struct {
    bool bc7;
    bool astc_6x6;
} images_gpu_formats_t;

// Gets each frame as soon as it's decoded, on the decoding thread, and owns its pixels. frames has
// the size and format, and counts the frames before this one. False stops decoding.
typedef bool (*images_frame_cb_t)(
    void* ctx,
    const images_frames_t* frames,
    uint8_t* pixels,
    float32_t duration);

// Where decoded frames go: with a callback they're streamed to it and out only gets the size, format
// and count, without one they're all collected in out
typedef struct {
    images_frame_cb_t func;
    void* ctx;
} images_stream_t;

// To RGBA32, only the first frame unless animated. False with the error if it can't be decoded.
bool images_decode(
    const char* path,
    bool animated,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error);
// A compressed cache, to its own format if the GPU supports it, else to one it can use
bool images_decode_cache(
    const char* path,
    bool animated,
    images_gpu_formats_t gpu,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error);
// Python's zstd compressed KTX files of BC7 or ASTC 6x6 frames, kept as is if the GPU supports
// them, else to RGBA32
bool images_decode_python_cache(
    const char* path,
    bool animated,
    images_gpu_formats_t gpu,
    const images_stream_t* stream,
    images_frames_t* out,
    m_string_ptr error);
// What a file is, picks how it's decoded
typedef enum : uint8_t {
    IMAGES_SOURCE_ORIGINAL,
    IMAGES_SOURCE_CACHE,
    IMAGES_SOURCE_PYTHON_CACHE,
} images_source_t;

// Decodes one frame at a time when asked, so decoding can stop and continue later where it was
typedef struct images_decoder_t images_decoder_t;
// Up to the first frame unless animated, like the decode functions. NULL with the error if it
// can't be read.
images_decoder_t* images_decoder_open(
    const char* path,
    images_source_t source,
    bool animated,
    images_gpu_formats_t gpu,
    m_string_ptr error);
// Size and format once known, and how many frames were decoded so far
const images_frames_t* images_decoder_info(const images_decoder_t* decoder);
// The next frame, owned by the caller. NULL at the end with an empty error, or with the error.
uint8_t* images_decoder_next(images_decoder_t* decoder, float32_t* duration, m_string_ptr error);
void images_decoder_close(images_decoder_t* decoder);
void images_frames_free(images_frames_t* frames);
// Takes tens of ms the first time, done by the first cache decode otherwise. Thread safe.
void images_decode_cache_init(void);

// Caches of RGBA32 frames, NULL with the error if it fails. Uses threads to compress.
void* images_compress(
    const images_frames_t* frames,
    tex_compress_t format,
    uint32_t threads,
    size_t* size,
    m_string_ptr error);

// AV1 encoder settings for animations, like ffmpeg's libsvtav1 -crf and -preset
#define IMAGES_AV1_CRF    15
#define IMAGES_AV1_PRESET 6

// Animated AVIF of RGBA32 frames, with alpha only if a pixel isn't opaque. NULL with the error if
// it fails. Uses threads to encode.
void* images_compress_av1(
    const images_frames_t* frames,
    uint32_t threads,
    size_t* size,
    m_string_ptr error);
