#include "format.h"

static bool images_format_starts(
    const uint8_t* data,
    size_t size,
    size_t offset,
    const char* magic,
    size_t magic_size) {
    return size >= offset + magic_size && memcmp(data + offset, magic, magic_size) == 0;
}

#define STARTS(offset, magic) images_format_starts(bytes, size, offset, magic, sizeof(magic) - 1)

const char* images_format_ext(const void* data, size_t size) {
    const uint8_t* bytes = data;
    if(STARTS(0, "\x89PNG\r\n\x1A\n")) return "png";
    if(STARTS(0, "\xFF\xD8\xFF")) return "jpeg";
    if(STARTS(0, "GIF87a") || STARTS(0, "GIF89a")) return "gif";
    if(STARTS(0, "RIFF") && STARTS(8, "WEBP")) return "webp";
    // Same brands as Pillow, container ones included
    if(STARTS(4, "ftyp") &&
       (STARTS(8, "avif") || STARTS(8, "avis") || STARTS(8, "mif1") || STARTS(8, "msf1"))) {
        return "avif";
    }
    if(STARTS(0, "BM")) return "bmp";
    if(STARTS(0, "II*\0") || STARTS(0, "MM\0*")) return "tiff";
    if(STARTS(0, "\0\0\1\0")) return "ico";
    return "img";
}
