#pragma once

#include <plat/plat.h>

// File extension for image data by its magic bytes, named like Python's Pillow formats, "img" if
// unknown like Python
const char* images_format_ext(const void* data, size_t size);
