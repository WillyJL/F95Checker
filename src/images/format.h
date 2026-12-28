#pragma once

#include <plat/plat.h>

// File extension for image data by its magic bytes, named like Python's Pillow formats, "img" if
// unknown like Python
const char* images_format_ext(const void* data, size_t size);

// GIFs, still ones too, AVIF sequences and KTX2 caches with more than one frame, by their magic
// bytes. Animated WebP and PNG count as still images, like before animation compression.
bool images_format_is_animation(const void* data, size_t size);
// Same from the start of the file, false if it can't be read
bool images_file_is_animation(const char* path);
