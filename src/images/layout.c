#include "layout.h"

#include "format.h"

#include <ctype.h>
#include <SDL3/SDL.h>
#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/hash.h>

#define PFX "Images"

#define IMAGES_PYTHON_CACHE_SUFFIX ".ktx.zst"
#define IMAGES_CACHE_SUFFIX        ".ktx2"

plat_path_t* images_cover_dir(plat_path_t* images_dir, game_id_t id) {
    char name[16];
    snprintf(name, sizeof(name), "%d", id);
    plat_path_t* path = plat_path_dup(images_dir);
    plat_path_join(path, name);
    return path;
}

plat_path_t* images_previews_dir(plat_path_t* images_dir, game_id_t id) {
    char name[16];
    snprintf(name, sizeof(name), "%d", id);
    plat_path_t* path = plat_path_dup(images_dir);
    plat_path_join(path, "previews");
    plat_path_join(path, name);
    return path;
}

typedef struct {
    const char* dir;
    SDL_PathType type;
    m_string_list_ptr names;
} images_listing_t;

static SDL_EnumerationResult images_list_files_add(void* ctx, const char* dir, const char* name) {
    images_listing_t* listing = ctx;
    m_string_t path;
    m_string_init_printf(path, "%s%s", dir, name);
    SDL_PathInfo info;
    if(SDL_GetPathInfo(m_string_get_cstr(path), &info) && info.type == listing->type) {
        m_string_list_push_back_new(listing->names);
        m_string_set_cstr(*m_string_list_back(listing->names), name);
    }
    m_string_clear(path);
    return SDL_ENUM_CONTINUE;
}

// Names of the files or dirs in a dir, none if it doesn't exist
static void images_list(plat_path_t* dir, SDL_PathType type, m_string_list_ptr names) {
    if(!plat_path_is_dir(dir)) return;
    images_listing_t listing = {.dir = plat_path_cstr(dir), .type = type, .names = names};
    if(!SDL_EnumerateDirectory(plat_path_cstr(dir), images_list_files_add, &listing)) {
        PLAT_LOG_W(PFX, "Can't list %s: %s", plat_path_cstr(dir), SDL_GetError());
    }
}

static void images_list_files(plat_path_t* dir, m_string_list_ptr names) {
    images_list(dir, SDL_PATHTYPE_FILE, names);
}

// Names like <id>.<ext>, rest points to the dot
static bool images_parse_name(const char* name, game_id_t* id, const char** rest) {
    const char* digits = name[0] == '-' ? name + 1 : name;
    size_t count = 0;
    while(digits[count] >= '0' && digits[count] <= '9') {
        count++;
    }
    if(count == 0 || count > 10 || digits[count] != '.') return false;
    const long long value = strtoll(name, NULL, 10);
    if(value < INT32_MIN || value > INT32_MAX) return false;
    *id = (game_id_t)value;
    *rest = digits + count;
    return true;
}

static bool images_ends_with(const char* name, const char* suffix) {
    const size_t size = strlen(name);
    const size_t suffix_size = strlen(suffix);
    return size > suffix_size && strcmp(name + size - suffix_size, suffix) == 0;
}

bool images_is_python_cache(const char* name) {
    return images_ends_with(name, IMAGES_PYTHON_CACHE_SUFFIX);
}

static void images_remove(plat_path_t* path) {
    if(!SDL_RemovePath(plat_path_cstr(path))) {
        PLAT_LOG_W(PFX, "Can't remove %s: %s", plat_path_cstr(path), SDL_GetError());
    }
}

static bool images_rename(plat_path_t* from, plat_path_t* to) {
    if(!SDL_RenamePath(plat_path_cstr(from), plat_path_cstr(to))) {
        PLAT_LOG_W(
            PFX,
            "Can't move %s to %s: %s",
            plat_path_cstr(from),
            plat_path_cstr(to),
            SDL_GetError());
        return false;
    }
    return true;
}

// Every file in the dir, then the dir
static void images_remove_dir(plat_path_t* dir) {
    m_string_list_t names;
    m_string_list_init(names);
    images_list_files(dir, names);
    for each(m_string_t*, name, m_string_list_t, names) {
        plat_path_t* path = plat_path_dup(dir);
        plat_path_join(path, m_string_get_cstr(*name));
        images_remove(path);
        plat_path_free(path);
    }
    m_string_list_clear(names);
    if(plat_path_is_dir(dir)) {
        images_remove(dir);
    }
}

size_t images_migrate(plat_path_t* images_dir) {
    m_string_list_t names;
    m_string_list_init(names);
    images_list_files(images_dir, names);

    game_id_set_t has_cover;
    game_id_set_init(has_cover);
    for each(m_string_t*, name, m_string_list_t, names) {
        game_id_t id;
        const char* rest;
        if(images_parse_name(m_string_get_cstr(*name), &id, &rest) &&
           !images_is_python_cache(m_string_get_cstr(*name))) {
            game_id_set_push(has_cover, id);
        }
    }

    // Covers first, so a cache is only deleted once its image is safe in the new place. Caches
    // that are the only copy are moved like covers, and converted by texture compression.
    size_t moved = 0;
    game_id_set_t cleared;
    game_id_set_init(cleared);
    for each(m_string_t*, name, m_string_list_t, names) {
        game_id_t id;
        const char* rest;
        if(!images_parse_name(m_string_get_cstr(*name), &id, &rest) ||
           (images_is_python_cache(m_string_get_cstr(*name)) &&
            game_id_set_get(has_cover, id) != NULL)) {
            continue;
        }
        plat_path_t* dir = images_cover_dir(images_dir, id);
        // Python only writes there when going back to it after migrating, so it's the newest cover
        if(game_id_set_get(cleared, id) == NULL) {
            images_remove_dir(dir);
            game_id_set_push(cleared, id);
        }
        plat_path_mkdir(dir, false);
        plat_path_t* from = plat_path_dup(images_dir);
        plat_path_join(from, m_string_get_cstr(*name));
        plat_path_join(dir, m_string_get_cstr(*name));
        if(images_rename(from, dir)) {
            moved++;
        }
        plat_path_free(from);
        plat_path_free(dir);
    }
    for each(m_string_t*, name, m_string_list_t, names) {
        game_id_t id;
        const char* rest;
        if(images_parse_name(m_string_get_cstr(*name), &id, &rest) &&
           images_is_python_cache(m_string_get_cstr(*name)) &&
           game_id_set_get(has_cover, id) != NULL) {
            plat_path_t* path = plat_path_dup(images_dir);
            plat_path_join(path, m_string_get_cstr(*name));
            images_remove(path);
            plat_path_free(path);
        }
    }

    game_id_set_clear(cleared);
    game_id_set_clear(has_cover);
    m_string_list_clear(names);
    if(moved > 0) {
        PLAT_LOG_I(PFX, "Moved %zu covers to the new layout", moved);
    }
    return moved;
}

void images_game_move(plat_path_t* images_dir, game_id_t old_id, game_id_t new_id) {
    // Leftovers of a removed game that had the same id
    images_game_delete(images_dir, new_id, false);

    plat_path_t* old_dir = images_cover_dir(images_dir, old_id);
    plat_path_t* new_dir = images_cover_dir(images_dir, new_id);
    if(plat_path_is_dir(old_dir) && images_rename(old_dir, new_dir)) {
        m_string_list_t names;
        m_string_list_init(names);
        images_list_files(new_dir, names);
        for each(m_string_t*, name, m_string_list_t, names) {
            game_id_t id;
            const char* rest;
            if(!images_parse_name(m_string_get_cstr(*name), &id, &rest) || id != old_id) continue;
            m_string_t new_name;
            m_string_init_printf(new_name, "%d%s", new_id, rest);
            plat_path_t* from = plat_path_dup(new_dir);
            plat_path_join(from, m_string_get_cstr(*name));
            plat_path_t* to = plat_path_dup(new_dir);
            plat_path_join(to, m_string_get_cstr(new_name));
            images_rename(from, to);
            plat_path_free(to);
            plat_path_free(from);
            m_string_clear(new_name);
        }
        m_string_list_clear(names);
    }
    plat_path_free(new_dir);
    plat_path_free(old_dir);

    old_dir = images_previews_dir(images_dir, old_id);
    new_dir = images_previews_dir(images_dir, new_id);
    if(plat_path_is_dir(old_dir)) {
        images_rename(old_dir, new_dir);
    }
    plat_path_free(new_dir);
    plat_path_free(old_dir);
}

void images_game_delete(plat_path_t* images_dir, game_id_t id, bool cover_only) {
    plat_path_t* dir = images_cover_dir(images_dir, id);
    images_remove_dir(dir);
    plat_path_free(dir);
    if(!cover_only) {
        dir = images_previews_dir(images_dir, id);
        images_remove_dir(dir);
        plat_path_free(dir);
    }
}

bool images_is_cache(const char* name) {
    return images_ends_with(name, IMAGES_CACHE_SUFFIX);
}

void images_cache_name(game_id_t id, tex_compress_t format, char* out, size_t size) {
    snprintf(
        out,
        size,
        "%d.%s" IMAGES_CACHE_SUFFIX,
        id,
        format == TEX_COMPRESS_BC7 ? "bc7" : "astc");
}

// Animated ones first like Python without texture compression, caches only if they are the only
// copy left by compress replace, Python's last. Caches are found by name when loading.
static int32_t images_cover_rank(const char* name) {
    if(images_ends_with(name, ".gif")) return 2;
    if(images_is_cache(name)) return 0;
    if(images_is_python_cache(name)) return -1;
    return 1;
}

void images_scan(plat_path_t* images_dir, images_covers_t covers) {
    m_string_list_t dirs;
    m_string_list_init(dirs);
    images_list(images_dir, SDL_PATHTYPE_DIRECTORY, dirs);
    m_string_list_t names;
    m_string_list_init(names);
    for each(m_string_t*, dir_name, m_string_list_t, dirs) {
        char* end;
        const long long dir_id = strtoll(m_string_get_cstr(*dir_name), &end, 10);
        if(*end != '\0' || end == m_string_get_cstr(*dir_name)) continue;
        plat_path_t* dir = plat_path_dup(images_dir);
        plat_path_join(dir, m_string_get_cstr(*dir_name));
        m_string_list_reset(names);
        images_list_files(dir, names);
        plat_path_free(dir);
        for each(m_string_t*, name, m_string_list_t, names) {
            game_id_t id;
            const char* rest;
            if(!images_parse_name(m_string_get_cstr(*name), &id, &rest) || id != dir_id ||
               images_ends_with(rest, IMAGES_TEMP_SUFFIX)) {
                continue;
            }
            m_string_t* current = images_covers_get(covers, id);
            if(current == NULL) {
                images_covers_set_at(covers, id, *name);
            } else if(
                images_cover_rank(m_string_get_cstr(*name)) >
                images_cover_rank(m_string_get_cstr(*current))) {
                m_string_set(*current, *name);
            }
        }
    }
    m_string_list_clear(names);
    m_string_list_clear(dirs);
}

bool images_set_cover(
    plat_path_t* images_dir,
    game_id_t id,
    const void* data,
    size_t size,
    m_string_ptr out) {
    plat_path_t* dir = images_cover_dir(images_dir, id);
    images_remove_dir(dir);
    if(out != NULL) {
        m_string_reset(out);
    }
    bool written = true;
    if(size > 0) {
        char name[32];
        snprintf(name, sizeof(name), "%d.%s", id, images_format_ext(data, size));
        plat_path_mkdir(dir, false);
        plat_path_join(dir, name);
        written = plat_path_write_raw(dir, data, size);
        if(written && out != NULL) {
            m_string_set_cstr(out, name);
        }
    }
    plat_path_free(dir);
    return written;
}

void images_keep_only(plat_path_t* images_dir, game_id_t id, const char* keep) {
    plat_path_t* dir = images_cover_dir(images_dir, id);
    m_string_list_t names;
    m_string_list_init(names);
    images_list_files(dir, names);
    for each(m_string_t*, name, m_string_list_t, names) {
        if(m_string_equal_cstr_p(*name, keep)) continue;
        plat_path_t* path = plat_path_dup(dir);
        plat_path_join(path, m_string_get_cstr(*name));
        images_remove(path);
        plat_path_free(path);
    }
    m_string_list_clear(names);
    plat_path_free(dir);
}

bool images_compress_texture(
    bool animation,
    bool preview,
    const images_compress_settings_t* settings) {
    if(settings->tex == TEX_COMPRESS_DISABLED) return false;
    if(animation) {
        return (preview ? settings->anim_previews : settings->anim_covers) ==
               ANIM_COMPRESS_TEXTURE;
    }
    return preview ? settings->tex_previews : settings->tex_covers;
}

images_compress_kind_t images_compress_kind(
    const char* name,
    bool animation,
    bool preview,
    const images_compress_settings_t* settings) {
    if(images_is_cache(name) || (preview && images_is_python_cache(name))) {
        return IMAGES_COMPRESS_NONE;
    }
    // Python's caches are only converted to the current format
    if(animation && !images_is_python_cache(name)) {
        const anim_compress_t anim = preview ? settings->anim_previews : settings->anim_covers;
        if(anim == ANIM_COMPRESS_AV1) {
            return images_ends_with(name, ".avif") ? IMAGES_COMPRESS_NONE : IMAGES_COMPRESS_AV1;
        }
        return images_compress_texture(true, preview, settings) ? IMAGES_COMPRESS_TEXTURE :
                                                                  IMAGES_COMPRESS_NONE;
    }
    return images_compress_texture(false, preview, settings) ? IMAGES_COMPRESS_TEXTURE :
                                                               IMAGES_COMPRESS_NONE;
}

// Up to the first dot, the id of covers and the digest of previews
static size_t images_stem_size(const char* name) {
    const char* dot = strchr(name, '.');
    return dot != NULL ? (size_t)(dot - name) : strlen(name);
}

void images_av1_name(const char* name, m_string_ptr out) {
    m_string_printf(out, "%.*s.avif", (int)images_stem_size(name), name);
}

void images_preview_cache_name(const char* file, tex_compress_t format, m_string_ptr out) {
    m_string_printf(
        out,
        "%.*s.%s" IMAGES_CACHE_SUFFIX,
        (int)images_stem_size(file),
        file,
        format == TEX_COMPRESS_BC7 ? "bc7" : "astc");
}

void images_preview_keep_only(plat_path_t* images_dir, game_id_t id, const char* keep) {
    plat_path_t* dir = images_previews_dir(images_dir, id);
    const size_t stem = images_stem_size(keep);
    m_string_list_t names;
    m_string_list_init(names);
    images_list_files(dir, names);
    for each(m_string_t*, name, m_string_list_t, names) {
        const char* cstr = m_string_get_cstr(*name);
        if(strcmp(cstr, keep) == 0 || strncmp(cstr, keep, stem) != 0 || cstr[stem] != '.') {
            continue;
        }
        plat_path_t* path = plat_path_dup(dir);
        plat_path_join(path, cstr);
        images_remove(path);
        plat_path_free(path);
    }
    m_string_list_clear(names);
    plat_path_free(dir);
}

void images_preview_digest(const char* url, char out[IMAGES_DIGEST_SIZE]) {
    uint8_t hash[WC_SHA_DIGEST_SIZE];
    plat_assert(wc_ShaHash((const uint8_t*)url, (word32)strlen(url), hash) == 0);
    for(size_t i = 0; i < sizeof(hash); i++) {
        snprintf(out + i * 2, 3, "%02x", hash[i]);
    }
}

static bool images_is_digest(const char* name) {
    for(size_t i = 0; i < IMAGES_DIGEST_SIZE - 1; i++) {
        if(!isxdigit((unsigned char)name[i])) return false;
    }
    return name[IMAGES_DIGEST_SIZE - 1] == '.';
}

static bool images_is_web_url(const char* url) {
    return strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0;
}

void images_previews_scan(
    plat_path_t* images_dir,
    game_id_t id,
    m_string_list_ptr urls,
    images_previews_t out) {
    images_previews_reset(out);
    m_string_list_t digests;
    m_string_list_init(digests);
    for each(m_string_t*, url, m_string_list_t, urls) {
        char digest[IMAGES_DIGEST_SIZE];
        images_preview_digest(m_string_get_cstr(*url), digest);
        m_string_list_push_back_new(digests);
        m_string_set_cstr(*m_string_list_back(digests), digest);
    }

    plat_path_t* dir = images_previews_dir(images_dir, id);
    m_string_list_t names;
    m_string_list_init(names);
    images_list_files(dir, names);
    for each(m_string_t*, name, m_string_list_t, names) {
        const char* cstr = m_string_get_cstr(*name);
        if(!images_is_digest(cstr)) continue;
        // Unfinished downloads are deleted too, nothing else writes there while scanning
        bool wanted = false;
        for each(m_string_t*, digest, m_string_list_t, digests) {
            if(images_ends_with(cstr, IMAGES_TEMP_SUFFIX)) break;
            wanted = wanted ||
                     strncmp(cstr, m_string_get_cstr(*digest), IMAGES_DIGEST_SIZE - 1) == 0;
        }
        if(wanted) continue;
        plat_path_t* path = plat_path_dup(dir);
        plat_path_join(path, cstr);
        images_remove(path);
        plat_path_free(path);
        m_string_reset(*name);
    }

    m_string_list_it_t digest;
    m_string_list_it(digest, digests);
    for each(m_string_t*, url, m_string_list_t, urls) {
        const char* digest_cstr = m_string_get_cstr(*m_string_list_cref(digest));
        m_string_list_next(digest);
        if(!images_is_web_url(m_string_get_cstr(*url))) continue;
        images_preview_t* preview = images_previews_push_new(out);
        m_string_set((*preview)->url, *url);
        // The preview over its caches, which are found by name when loading
        for each(m_string_t*, name, m_string_list_t, names) {
            const char* cstr = m_string_get_cstr(*name);
            if(images_is_digest(cstr) && strncmp(cstr, digest_cstr, IMAGES_DIGEST_SIZE - 1) == 0 &&
               (m_string_empty_p((*preview)->file) ||
                images_is_cache(m_string_get_cstr((*preview)->file)))) {
                m_string_set((*preview)->file, *name);
            }
        }
    }
    m_string_list_clear(names);
    plat_path_free(dir);
    m_string_list_clear(digests);
}

bool images_preview_save(
    plat_path_t* images_dir,
    game_id_t id,
    const char* url,
    const void* data,
    size_t size,
    m_string_ptr out) {
    char digest[IMAGES_DIGEST_SIZE];
    images_preview_digest(url, digest);
    char name[IMAGES_DIGEST_SIZE + 8];
    snprintf(name, sizeof(name), "%s.%s", digest, images_format_ext(data, size));
    plat_path_t* path = images_previews_dir(images_dir, id);
    plat_path_mkdir(path, true);
    plat_path_join(path, name);
    m_string_t temp;
    m_string_init_printf(temp, "%s" IMAGES_TEMP_SUFFIX, plat_path_cstr(path));
    plat_path_t* temp_path = plat_path_init(m_string_get_cstr(temp));
    const bool written = plat_path_write_raw(temp_path, data, size) &&
                         images_rename(temp_path, path);
    if(written && out != NULL) {
        m_string_set_cstr(out, name);
    }
    plat_path_free(temp_path);
    m_string_clear(temp);
    plat_path_free(path);
    return written;
}

void images_previews_list(plat_path_t* images_dir, images_preview_files_t out) {
    images_preview_files_reset(out);
    plat_path_t* previews_dir = plat_path_dup(images_dir);
    plat_path_join(previews_dir, "previews");
    m_string_list_t dirs;
    m_string_list_init(dirs);
    images_list(previews_dir, SDL_PATHTYPE_DIRECTORY, dirs);
    m_string_list_t names;
    m_string_list_init(names);
    for each(m_string_t*, dir_name, m_string_list_t, dirs) {
        char* end;
        const long long id = strtoll(m_string_get_cstr(*dir_name), &end, 10);
        if(*end != '\0' || end == m_string_get_cstr(*dir_name) || id < INT32_MIN ||
           id > INT32_MAX) {
            continue;
        }
        plat_path_t* dir = plat_path_dup(previews_dir);
        plat_path_join(dir, m_string_get_cstr(*dir_name));
        m_string_list_reset(names);
        images_list_files(dir, names);
        plat_path_free(dir);
        const size_t first = images_preview_files_size(out);
        for each(m_string_t*, name, m_string_list_t, names) {
            const char* cstr = m_string_get_cstr(*name);
            if(!images_is_digest(cstr) || images_ends_with(cstr, IMAGES_TEMP_SUFFIX)) continue;
            // Like scanning a game's previews, the preview over its caches
            images_preview_file_t* same = NULL;
            for(size_t i = first; i < images_preview_files_size(out); i++) {
                images_preview_file_t* other = images_preview_files_get(out, i);
                if(strncmp(m_string_get_cstr((*other)->file), cstr, IMAGES_DIGEST_SIZE - 1) == 0) {
                    same = other;
                }
            }
            if(same == NULL) {
                same = images_preview_files_push_new(out);
                (*same)->id = (game_id_t)id;
            } else if(!images_is_cache(m_string_get_cstr((*same)->file))) {
                continue;
            }
            m_string_set((*same)->file, *name);
        }
    }
    m_string_list_clear(names);
    m_string_list_clear(dirs);
    plat_path_free(previews_dir);
}
