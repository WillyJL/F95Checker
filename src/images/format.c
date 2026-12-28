#include "format.h"

#include <SDL3/SDL_iostream.h>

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

// Enough for the ftyp box with its brands
#define IMAGES_FORMAT_HEAD_SIZE 64

bool images_format_is_animation(const void* data, size_t size) {
    const uint8_t* bytes = data;
    if(STARTS(0, "GIF87a") || STARTS(0, "GIF89a")) return true;
    // Frames are the layers of an array texture
    if(STARTS(0, "\xABKTX 20\xBB\r\n\x1A\n")) {
        return size >= 36 && (bytes[32] | bytes[33] << 8 | bytes[34] << 16 | bytes[35] << 24) > 1;
    }
    if(!STARTS(4, "ftyp") || size < 8) return false;
    // Major brand, then the compatible ones after the minor version
    const size_t box_size = MIN(
        (size_t)bytes[0] << 24 | (size_t)bytes[1] << 16 | (size_t)bytes[2] << 8 | (size_t)bytes[3],
        size);
    for(size_t offset = 8; offset + 4 <= box_size; offset += offset == 8 ? 8 : 4) {
        if(STARTS(offset, "avis")) return true;
    }
    return false;
}

bool images_file_is_animation(const char* path) {
    SDL_IOStream* file = SDL_IOFromFile(path, "rb");
    if(file == NULL) return false;
    uint8_t head[IMAGES_FORMAT_HEAD_SIZE];
    const size_t size = SDL_ReadIO(file, head, sizeof(head));
    SDL_CloseIO(file);
    return images_format_is_animation(head, size);
}
