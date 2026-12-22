#include "settings.h"

static int32_t settings_hex_digit(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool settings_color_parse(const char* hex, ImColor4* out) {
    const size_t len = strlen(hex);
    if(hex[0] != '#' || (len != 7 && len != 9)) return false;
    float32_t channels[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    for(size_t i = 0; i < (len - 1) / 2; i++) {
        const int32_t high = settings_hex_digit(hex[1 + i * 2]);
        const int32_t low = settings_hex_digit(hex[2 + i * 2]);
        if(high < 0 || low < 0) return false;
        channels[i] = (float32_t)(high * 16 + low) / 255.0f;
    }
    *out = (ImColor4){channels[0], channels[1], channels[2], channels[3]};
    return true;
}

static ImColor4 settings_color_default(const char* hex) {
    ImColor4 color;
    plat_assert(settings_color_parse(hex, &color));
    return color;
}

void settings_style_defaults(settings_t* settings) {
    settings->style_corner_radius = SETTINGS_DEF_STYLE_CORNERS;
    settings->style_accent = settings_color_default(SETTINGS_DEF_STYLE_ACCENT);
    settings->style_alt_bg = settings_color_default(SETTINGS_DEF_STYLE_ALT_BG);
    settings->style_bg = settings_color_default(SETTINGS_DEF_STYLE_BG);
    settings->style_border = settings_color_default(SETTINGS_DEF_STYLE_BORDER);
    settings->style_text = settings_color_default(SETTINGS_DEF_STYLE_TEXT);
    settings->style_text_dim = settings_color_default(SETTINGS_DEF_STYLE_TEXT_DIM);
}
