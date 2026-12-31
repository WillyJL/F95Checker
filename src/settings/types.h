#pragma once

#include <dcimgui/dcimgui.h>
#include <plat/plat.h>

typedef enum : uint8_t {
    DISPLAY_MODE_LIST = 1,
    DISPLAY_MODE_GRID = 2,
    DISPLAY_MODE_KANBAN = 3,
} display_mode_t;
typedef struct {
    const char* icon;
} display_mode_info_t;
extern const display_mode_info_t display_mode[];

typedef enum : uint8_t {
    PROXY_TYPE_DISABLED = 1,
    PROXY_TYPE_SOCKS4 = 2,
    PROXY_TYPE_SOCKS5 = 3,
    PROXY_TYPE_HTTP = 4,
} proxy_type_t;

typedef enum : uint8_t {
    TAG_HIGHLIGHT_NONE = 0,
    TAG_HIGHLIGHT_POSITIVE = 1,
    TAG_HIGHLIGHT_NEGATIVE = 2,
    TAG_HIGHLIGHT_CRITICAL = 3,
} tag_highlight_t;
typedef struct {
    ImColor4 color;
} tag_highlight_info_t;
extern const tag_highlight_info_t tag_highlight[];

// Not in Python. AV1 converts animated images to animated AVIF, replacing them, texture
// compresses them like still images in the tex_compress format.
typedef enum : uint8_t {
    ANIM_COMPRESS_DISABLED = 1,
    ANIM_COMPRESS_AV1 = 2,
    ANIM_COMPRESS_TEXTURE = 3,
} anim_compress_t;

typedef enum : uint8_t {
    TEX_COMPRESS_DISABLED = 1,
    TEX_COMPRESS_ASTC = 2,
    TEX_COMPRESS_BC7 = 3,
} tex_compress_t;
