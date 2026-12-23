#include "exe.h"

#include <SDL3/SDL.h>

#if PLAT_OS == PLAT_OS_WINDOWS
#define GAME_EXE_SEP '\\'
#else
#define GAME_EXE_SEP '/'
#endif

bool game_exe_is_uri(const char* text) {
    // ^[A-Za-z][A-Za-z0-9+\-.]*://
    if(!isascii(text[0]) || !isalpha(text[0])) return false;
    const char* c = text + 1;
    while(isascii(*c) && (isalnum(*c) || *c == '+' || *c == '-' || *c == '.')) {
        c++;
    }
    return strncmp(c, "://", 3) == 0;
}

void game_exe_clean_str(const char* text, m_string_ptr out) {
    m_string_reset(out);
    bool space = false;
    for(const char* c = text; *c != '\0'; c++) {
        if(*c == '&') {
            if(space && !m_string_empty_p(out)) m_string_push_back(out, ' ');
            space = false;
            m_string_cat_cstr(out, "and");
        } else if(isascii(*c) && isalnum(*c)) {
            if(space && !m_string_empty_p(out)) m_string_push_back(out, ' ');
            space = false;
            m_string_push_back(out, *c);
        } else if(*c == ' ') {
            // Only spaces survive the charset, so they're the only whitespace to collapse
            space = true;
        }
    }
}

static size_t game_exe_codepoints(const char* text, uint32_t** out) {
    const size_t len = strlen(text);
    uint32_t* codepoints = malloc(MAX(len, 1) * sizeof(uint32_t));
    size_t count = 0;
    while(*text != '\0') {
        const uint32_t codepoint = SDL_StepUTF8(&text, NULL);
        codepoints[count++] = codepoint < 0x80 ? (uint32_t)tolower((int)codepoint) : codepoint;
    }
    *out = codepoints;
    return count;
}

static int game_exe_codepoint_cmp(const void* a, const void* b) {
    const uint32_t x = *(const uint32_t*)a;
    const uint32_t y = *(const uint32_t*)b;
    return (x > y) - (x < y);
}

// Python lowercases all of Unicode, here only ASCII is
float64_t game_exe_quick_ratio(const char* a, const char* b) {
    uint32_t* a_codepoints;
    uint32_t* b_codepoints;
    const size_t a_count = game_exe_codepoints(a, &a_codepoints);
    const size_t b_count = game_exe_codepoints(b, &b_codepoints);
    qsort(a_codepoints, a_count, sizeof(uint32_t), game_exe_codepoint_cmp);
    qsort(b_codepoints, b_count, sizeof(uint32_t), game_exe_codepoint_cmp);
    size_t matches = 0;
    for(size_t i = 0, j = 0; i < a_count && j < b_count;) {
        if(a_codepoints[i] == b_codepoints[j]) {
            matches++;
            i++;
            j++;
        } else if(a_codepoints[i] < b_codepoints[j]) {
            i++;
        } else {
            j++;
        }
    }
    free(a_codepoints);
    free(b_codepoints);
    const size_t total = a_count + b_count;
    return total == 0 ? 1.0 : 2.0 * (float64_t)matches / (float64_t)total;
}

bool game_exe_is_absolute(const char* path) {
#if PLAT_OS == PLAT_OS_WINDOWS
    if(isascii(path[0]) && isalpha(path[0]) && path[1] == ':') {
        return path[2] == '\\' || path[2] == '/';
    }
    return (path[0] == '\\' || path[0] == '/') && (path[1] == '\\' || path[1] == '/');
#else
    return path[0] == '/';
#endif
}

static bool game_exe_is_sep(char c) {
#if PLAT_OS == PLAT_OS_WINDOWS
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

// Lexically like pathlib: forward slashes, no repeated or trailing separators and no . parts
static void game_exe_clean_path(const char* path, m_string_ptr out) {
    m_string_reset(out);
    const char* c = path;
    if(game_exe_is_sep(*c)) {
        m_string_push_back(out, '/');
#if PLAT_OS == PLAT_OS_WINDOWS
        // UNC paths keep their double separator
        if(game_exe_is_sep(c[1])) m_string_push_back(out, '/');
#endif
    }
    while(*c != '\0') {
        while(game_exe_is_sep(*c))
            c++;
        const char* end = c;
        while(*end != '\0' && !game_exe_is_sep(*end))
            end++;
        const size_t len = (size_t)(end - c);
        if(len > 0 && !(len == 1 && *c == '.')) {
            const size_t size = m_string_size(out);
            if(size > 0 && m_string_get_char(out, size - 1) != '/') {
                m_string_push_back(out, '/');
            }
            m_string_cat_printf(out, "%.*s", (int)len, c);
        }
        c = end;
    }
    if(m_string_empty_p(out) && *path != '\0') m_string_set(out, ".");
}

static void game_exe_native_seps(m_string_ptr path) {
#if PLAT_OS == PLAT_OS_WINDOWS
    m_string_replace_all_cstr(path, "/", "\\");
#else
    UNUSED(path);
#endif
}

static bool game_exe_has_base(const char* base) {
    return base != NULL && base[0] != '\0';
}

// Relative part if path is inside base, like Python's base in path.parents, NULL if it isn't
static const char* game_exe_inside(m_string_ptr path, m_string_ptr base) {
    const size_t base_len = m_string_size(base);
    const char* path_cstr = m_string_get_cstr(path);
    if(m_string_size(path) <= base_len) return NULL;
#if PLAT_OS == PLAT_OS_WINDOWS
    if(SDL_strncasecmp(path_cstr, m_string_get_cstr(base), base_len) != 0) return NULL;
#else
    if(strncmp(path_cstr, m_string_get_cstr(base), base_len) != 0) return NULL;
#endif
    // Root base already ends with a separator
    if(m_string_get_char(base, base_len - 1) == '/') return path_cstr + base_len;
    if(path_cstr[base_len] != '/') return NULL;
    return path_cstr + base_len + 1;
}

void game_exe_resolve(const char* executable, const char* base, m_string_ptr out) {
    if(game_exe_is_uri(executable)) {
        m_string_set(out, executable);
        return;
    }
    if(game_exe_has_base(base) && !game_exe_is_absolute(executable)) {
        m_string_t joined;
        m_string_init_printf(joined, "%s/%s", base, executable);
        game_exe_clean_path(m_string_get_cstr(joined), out);
        m_string_clear(joined);
    } else {
        game_exe_clean_path(executable, out);
    }
    game_exe_native_seps(out);
}

void game_exe_normalize(const char* executable, const char* base, m_string_ptr out) {
    if(game_exe_is_uri(executable)) {
        m_string_set(out, executable);
        return;
    }
    game_exe_clean_path(executable, out);
    if(!game_exe_has_base(base)) return;
    m_string_t clean_base;
    m_string_init(clean_base);
    game_exe_clean_path(base, clean_base);
    const char* relative = game_exe_inside(out, clean_base);
    if(relative != NULL) {
        m_string_t copy;
        m_string_init_set(copy, relative);
        m_string_move(out, copy);
    }
    m_string_clear(clean_base);
}

static bool game_exe_exists(const char* path, bool dir_ok) {
    SDL_PathInfo info;
    if(!SDL_GetPathInfo(path, &info)) return false;
    if(info.type == SDL_PATHTYPE_FILE) return true;
    return dir_ok && info.type == SDL_PATHTYPE_DIRECTORY;
}

static bool game_exe_is_dir(const char* path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

bool game_exe_validate(game_t* game, const char* base) {
    const bool has_base = game_exe_has_base(base);
    bool changed = false;
    m_string_t path;
    m_string_init(path);
    m_bitset_reset(game->executables_valids);
    game->executables_valid = true;
    for each(m_string_t*, executable, m_string_list_t, game->executables) {
        const char* exe = m_string_get_cstr(*executable);
        bool valid;
        if(game_exe_is_uri(exe)) {
            valid = true;
        } else if(has_base) {
            // With a base dir folders are valid too, like Python
            if(game_exe_is_absolute(exe)) {
                game_exe_normalize(exe, base, path);
                if(!m_string_equal_p(path, *executable) &&
                   !game_exe_is_absolute(m_string_get_cstr(path))) {
                    m_string_set(*executable, path);
                    changed = true;
                    exe = m_string_get_cstr(*executable);
                }
            }
            game_exe_resolve(exe, base, path);
            valid = game_exe_exists(m_string_get_cstr(path), true);
        } else {
            // Folders are only valid as macOS app bundles without a base dir, like Python
            const char* extension = strrchr(exe, '.');
            const bool app_bundle = PLAT_OS == PLAT_OS_MACOS && extension != NULL &&
                                    strcmp(extension, ".app") == 0;
            valid = game_exe_exists(exe, app_bundle);
        }
        m_bitset_push_back(game->executables_valids, valid);
        game->executables_valid &= valid;
    }
    m_string_clear(path);
    return changed;
}

int32_t game_exe_find(const game_t* game, const char* executable) {
    int32_t index = 0;
    for each(m_string_t*, exe, m_string_list_t, game->executables) {
        if(m_string_equal_cstr_p(*exe, executable)) return index;
        index++;
    }
    return -1;
}

bool game_exe_valid(const game_t* game, size_t index) {
    if(index >= m_bitset_size(game->executables_valids)) return false;
    return m_bitset_get(game->executables_valids, index);
}

bool game_exe_add(game_t* game, const char* executable, const char* base) {
    m_string_t normalized;
    m_string_init(normalized);
    game_exe_normalize(executable, base, normalized);
    const bool added = game_exe_find(game, m_string_get_cstr(normalized)) < 0;
    if(added) {
        m_string_list_push_back(game->executables, normalized);
    }
    m_string_clear(normalized);
    return added;
}

static SDL_EnumerationResult game_exe_list_dirs(
    void* userdata,
    const char* dirname,
    const char* fname) {
    m_string_list_ptr dirs = userdata;
    m_string_t path;
    m_string_init_printf(path, "%s%s", dirname, fname);
    if(game_exe_is_dir(m_string_get_cstr(path))) {
        m_string_t name;
        m_string_init_set(name, fname);
        m_string_list_push_back(dirs, name);
        m_string_clear(name);
    }
    m_string_clear(path);
    return SDL_ENUM_CONTINUE;
}

void game_exe_fuzzy_subdir(m_string_ptr where, const char* match, bool best_partial_match) {
    m_string_t clean;
    m_string_init(clean);
    game_exe_clean_str(match, clean);
    m_string_t path;
    m_string_init_printf(path, "%s/%s", m_string_get_cstr(where), m_string_get_cstr(clean));
    m_string_t candidate;
    m_string_init(candidate);
    game_exe_clean_path(m_string_get_cstr(path), candidate);
    if(game_exe_is_dir(m_string_get_cstr(candidate))) {
        m_string_set(where, candidate);
    } else {
        m_string_list_t dirs;
        m_string_list_init(dirs);
        SDL_EnumerateDirectory(m_string_get_cstr(where), game_exe_list_dirs, dirs);
        const char* found = NULL;
        if(best_partial_match) {
            size_t partial = 0;
            for each(m_string_t*, dir, m_string_list_t, dirs) {
                if(SDL_strcasestr(m_string_get_cstr(*dir), m_string_get_cstr(clean)) != NULL) {
                    found = m_string_get_cstr(*dir);
                    partial++;
                }
            }
            if(partial != 1) found = NULL;
        }
        if(found == NULL) {
            // Python takes the alphabetically last folder and checks only its similarity, here
            // the most similar folder is the one checked
            float64_t best = 0.0;
            for each(m_string_t*, dir, m_string_list_t, dirs) {
                const float64_t ratio = game_exe_quick_ratio(m_string_get_cstr(*dir), match);
                if(ratio > best) {
                    best = ratio;
                    found = m_string_get_cstr(*dir);
                }
            }
            if(best <= 0.85) found = NULL;
        }
        if(found != NULL) {
            m_string_printf(path, "%s/%s", m_string_get_cstr(where), found);
            game_exe_clean_path(m_string_get_cstr(path), where);
        }
        m_string_list_clear(dirs);
    }
    m_string_clear(candidate);
    m_string_clear(path);
    m_string_clear(clean);
}

void game_exe_start_dir(const game_t* game, const char* base, m_string_ptr out) {
    m_string_reset(out);
    if(!game_exe_has_base(base)) return;
    game_exe_clean_path(base, out);
    const char* type_name = game_type_is_valid(game->type) ? game_type[game->type].name : "";
    game_exe_fuzzy_subdir(out, type_name, false);
    game_exe_fuzzy_subdir(out, m_string_get_cstr(game->developer), false);
    game_exe_fuzzy_subdir(out, m_string_get_cstr(game->name), true);
    static const char collection[] = " collection";
    const size_t name_len = m_string_size(game->name);
    const size_t collection_len = sizeof(collection) - 1;
    if(name_len >= collection_len &&
       SDL_strcasecmp(m_string_get_cstr(game->name) + name_len - collection_len, collection) ==
           0) {
        m_string_t name;
        m_string_init_printf(
            name,
            "%.*s",
            (int)(name_len - collection_len),
            m_string_get_cstr(game->name));
        game_exe_fuzzy_subdir(out, m_string_get_cstr(name), true);
        m_string_clear(name);
    }
    game_exe_native_seps(out);
}

static bool game_exe_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool game_exe_split_args(const char* text, m_string_list_ptr out) {
    m_string_list_reset(out);
    m_string_t token;
    m_string_init(token);
    bool in_token = false;
    bool ok = true;
    const char* c = text;
    while(*c != '\0') {
        if(game_exe_is_space(*c)) {
            if(in_token) {
                m_string_list_push_back(out, token);
                m_string_reset(token);
                in_token = false;
            }
            c++;
        } else if(*c == '\\') {
            if(c[1] == '\0') {
                ok = false;
                break;
            }
            m_string_push_back(token, c[1]);
            in_token = true;
            c += 2;
        } else if(*c == '\'') {
            const char* end = strchr(c + 1, '\'');
            if(end == NULL) {
                ok = false;
                break;
            }
            m_string_cat_printf(token, "%.*s", (int)(end - c - 1), c + 1);
            in_token = true;
            c = end + 1;
        } else if(*c == '"') {
            c++;
            while(*c != '\0' && *c != '"') {
                if(*c == '\\' && (c[1] == '"' || c[1] == '\\')) c++;
                m_string_push_back(token, *c);
                c++;
            }
            if(*c == '\0') {
                ok = false;
                break;
            }
            in_token = true;
            c++;
        } else {
            m_string_push_back(token, *c);
            in_token = true;
            c++;
        }
    }
    if(ok && in_token) m_string_list_push_back(out, token);
    m_string_clear(token);
    if(!ok) m_string_list_reset(out);
    return ok;
}

void game_exe_join_args(m_string_list_ptr args, m_string_ptr out) {
    m_string_reset(out);
    for each(m_string_t*, arg, m_string_list_t, args) {
        if(!m_string_empty_p(out)) m_string_push_back(out, ' ');
        const char* text = m_string_get_cstr(*arg);
        bool safe = text[0] != '\0';
        for(const char* c = text; *c != '\0' && safe; c++) {
            safe = isascii(*c) && (isalnum(*c) || strchr("_@%+=:,./-", *c) != NULL);
        }
        if(safe) {
            m_string_cat(out, *arg);
            continue;
        }
        m_string_push_back(out, '\'');
        for(const char* c = text; *c != '\0'; c++) {
            if(*c == '\'') {
                m_string_cat_cstr(out, "'\"'\"'");
            } else {
                m_string_push_back(out, *c);
            }
        }
        m_string_push_back(out, '\'');
    }
}

static void game_exe_strip(const char* text, m_string_ptr out) {
    while(*text != '\0' && isascii(*text) && isspace(*text))
        text++;
    size_t len = strlen(text);
    while(len > 0 && isascii(text[len - 1]) && isspace(text[len - 1]))
        len--;
    m_string_set_cstrn(out, text, len);
}

void game_exe_wrapper(const game_t* game, const m_string_t* default_wrappers, m_string_ptr out) {
    game_exe_strip(m_string_get_cstr(game->launch_wrapper[PLAT_OS]), out);
    if(!m_string_empty_p(out) || !game_type_is_valid(game->type)) return;
    game_exe_strip(m_string_get_cstr(default_wrappers[game->type]), out);
}

bool game_exe_wrapper_args(const char* wrapper, const char* exe, m_string_list_ptr out) {
    if(!game_exe_split_args(wrapper, out)) return false;
    static const char command[] = "%command%";
    bool replaced = false;
    m_string_t arg_replaced;
    m_string_init(arg_replaced);
    for each(m_string_t*, arg, m_string_list_t, out) {
        // M*LIB's replace_all overflows when the replacement is longer and it isn't at the end
        const char* text = m_string_get_cstr(*arg);
        const char* found = strstr(text, command);
        if(found == NULL) continue;
        m_string_reset(arg_replaced);
        for(; found != NULL; found = strstr(text, command)) {
            m_string_cat_printf(arg_replaced, "%.*s%s", (int)(found - text), text, exe);
            text = found + sizeof(command) - 1;
        }
        m_string_cat_cstr(arg_replaced, text);
        m_string_swap(*arg, arg_replaced);
        replaced = true;
    }
    m_string_clear(arg_replaced);
    if(!replaced) {
        m_string_t exe_arg;
        m_string_init_set(exe_arg, exe);
        m_string_list_push_back(out, exe_arg);
        m_string_clear(exe_arg);
    }
    return true;
}

void game_exe_launched_name(const char* executable, const char* base, m_string_ptr out) {
    if(game_exe_is_uri(executable)) {
        if(strncmp(executable, "https://", 8) == 0) {
            executable += 8;
        } else if(strncmp(executable, "http://", 7) == 0) {
            executable += 7;
        }
        m_string_set(out, executable);
    } else if(game_exe_has_base(base) && !game_exe_is_absolute(executable)) {
        m_string_set(out, executable);
    } else {
        // Like pathlib's name, the last part ignoring trailing separators
        m_string_t clean;
        m_string_init(clean);
        game_exe_clean_path(executable, clean);
        const char* name = strrchr(m_string_get_cstr(clean), '/');
        m_string_set(out, name != NULL ? name + 1 : m_string_get_cstr(clean));
        m_string_clear(clean);
    }
}
