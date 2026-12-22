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

typedef enum {
    SETTINGS_TOML_KEY_UNKNOWN = -1,
    SETTINGS_TOML_KEY_CORNER_RADIUS,
    SETTINGS_TOML_KEY_ACCENT,
    SETTINGS_TOML_KEY_ALT_BG,
    SETTINGS_TOML_KEY_BG,
    SETTINGS_TOML_KEY_BORDER,
    SETTINGS_TOML_KEY_TEXT,
    SETTINGS_TOML_KEY_TEXT_DIM,
    _SETTINGS_TOML_KEY_MAX,
} settings_toml_key_t;

static const char* settings_toml_keys[] = {
    [SETTINGS_TOML_KEY_CORNER_RADIUS] = "corner_radius",
    [SETTINGS_TOML_KEY_ACCENT] = "accent",
    [SETTINGS_TOML_KEY_ALT_BG] = "alt_bg",
    [SETTINGS_TOML_KEY_BG] = "bg",
    [SETTINGS_TOML_KEY_BORDER] = "border",
    [SETTINGS_TOML_KEY_TEXT] = "text",
    [SETTINGS_TOML_KEY_TEXT_DIM] = "text_dim",
};

static const char* settings_toml_skip_space(const char* p) {
    while(*p == ' ' || *p == '\t') {
        p++;
    }
    return p;
}

// Only whitespace and maybe a comment until the end of the line
static bool settings_toml_line_end(const char* p) {
    p = settings_toml_skip_space(p);
    return *p == '\0' || *p == '#';
}

// Basic "..." or literal '...' string on one line, p is past it after
static bool settings_toml_string(const char** p, m_string_ptr out) {
    const char quote = **p;
    if(quote != '"' && quote != '\'') return false;
    m_string_reset(out);
    for(const char* c = *p + 1; *c != '\0'; c++) {
        if(*c == quote) {
            *p = c + 1;
            return true;
        }
        if(quote == '"' && *c == '\\') {
            c++;
            switch(*c) {
            case '"':
            case '\\':
                m_string_push_back(out, *c);
                break;
            case 't':
                m_string_push_back(out, '\t');
                break;
            default:
                return false;
            }
            continue;
        }
        m_string_push_back(out, *c);
    }
    return false;
}

// Decimal integer, with optional sign and underscores between digits
static bool settings_toml_integer(const char** p, int64_t* out) {
    const char* c = *p;
    const bool negative = *c == '-';
    if(*c == '-' || *c == '+') c++;
    if(*c < '0' || *c > '9') return false;
    int64_t value = 0;
    for(; (*c >= '0' && *c <= '9') || (*c == '_' && c[1] >= '0' && c[1] <= '9'); c++) {
        if(*c == '_') continue;
        if(value > (INT32_MAX - (*c - '0')) / 10) return false;
        value = value * 10 + (*c - '0');
    }
    *out = negative ? -value : value;
    *p = c;
    return true;
}

// Parses one line into the values, false if it isn't valid
static bool settings_toml_line(
    const char* line,
    bool* in_table,
    bool seen[_SETTINGS_TOML_KEY_MAX],
    int64_t* corner_radius,
    ImColor4 colors[_SETTINGS_TOML_KEY_MAX]) {
    const char* p = settings_toml_skip_space(line);
    if(settings_toml_line_end(p)) return true;

    // Keys after a table header aren't top level, Python wouldn't see them
    if(*p == '[') {
        const char* end = strchr(p, ']');
        if(end == NULL) return false;
        if(end[1] == ']') end++;
        *in_table = true;
        return settings_toml_line_end(end + 1);
    }

    const char* key_start = p;
    while(
        (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ||
        *p == '_' || *p == '-' || *p == '.') {
        p++;
    }
    const size_t key_len = (size_t)(p - key_start);
    if(key_len == 0) return false;
    p = settings_toml_skip_space(p);
    if(*p != '=') return false;
    p = settings_toml_skip_space(p + 1);

    settings_toml_key_t key = SETTINGS_TOML_KEY_UNKNOWN;
    for(settings_toml_key_t i = 0; i < _SETTINGS_TOML_KEY_MAX; i++) {
        if(strlen(settings_toml_keys[i]) == key_len &&
           strncmp(settings_toml_keys[i], key_start, key_len) == 0) {
            key = i;
        }
    }
    // Other values aren't checked, all TOML types would be too much for a styles file
    if(key == SETTINGS_TOML_KEY_UNKNOWN || *in_table) {
        return *p != '\0';
    }
    if(seen[key]) return false;
    seen[key] = true;

    if(key == SETTINGS_TOML_KEY_CORNER_RADIUS) {
        return settings_toml_integer(&p, corner_radius) && settings_toml_line_end(p);
    }
    m_string_t hex;
    m_string_init(hex);
    const bool valid = settings_toml_string(&p, hex) && settings_toml_line_end(p) &&
                       settings_color_parse(m_string_get_cstr(hex), &colors[key]);
    m_string_clear(hex);
    return valid;
}

bool settings_style_load_toml(settings_t* settings, const char* toml) {
    bool in_table = false;
    bool seen[_SETTINGS_TOML_KEY_MAX] = {0};
    int64_t corner_radius = SETTINGS_DEF_STYLE_CORNERS;
    ImColor4 colors[_SETTINGS_TOML_KEY_MAX] = {
        [SETTINGS_TOML_KEY_ACCENT] = settings_color_default(SETTINGS_DEF_STYLE_ACCENT),
        [SETTINGS_TOML_KEY_ALT_BG] = settings_color_default(SETTINGS_DEF_STYLE_ALT_BG),
        [SETTINGS_TOML_KEY_BG] = settings_color_default(SETTINGS_DEF_STYLE_BG),
        [SETTINGS_TOML_KEY_BORDER] = settings_color_default(SETTINGS_DEF_STYLE_BORDER),
        [SETTINGS_TOML_KEY_TEXT] = settings_color_default(SETTINGS_DEF_STYLE_TEXT),
        [SETTINGS_TOML_KEY_TEXT_DIM] = settings_color_default(SETTINGS_DEF_STYLE_TEXT_DIM),
    };

    m_string_t line;
    m_string_init(line);
    bool valid = true;
    for(const char* start = toml; valid && *start != '\0';) {
        const char* end = strchr(start, '\n');
        const size_t len = end != NULL ? (size_t)(end - start) : strlen(start);
        m_string_set_cstrn(line, start, len);
        if(len > 0 && m_string_get_char(line, len - 1) == '\r') {
            m_string_left(line, len - 1);
        }
        valid = settings_toml_line(
            m_string_get_cstr(line),
            &in_table,
            seen,
            &corner_radius,
            colors);
        start += len + (end != NULL ? 1 : 0);
    }
    m_string_clear(line);
    if(!valid) return false;

    settings->style_corner_radius = (int32_t)corner_radius;
    settings->style_accent = colors[SETTINGS_TOML_KEY_ACCENT];
    settings->style_alt_bg = colors[SETTINGS_TOML_KEY_ALT_BG];
    settings->style_bg = colors[SETTINGS_TOML_KEY_BG];
    settings->style_border = colors[SETTINGS_TOML_KEY_BORDER];
    settings->style_text = colors[SETTINGS_TOML_KEY_TEXT];
    settings->style_text_dim = colors[SETTINGS_TOML_KEY_TEXT_DIM];
    return true;
}
