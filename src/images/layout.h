#pragma once

#include <plat/plat.h>

#include "game/game.h"
#include "settings/types.h"

// Written there first, then renamed once complete
#define IMAGES_TEMP_SUFFIX ".tmp"

// Covers are in images/<id>/<id>.<ext>, with their caches next to them, and previews in
// images/previews/<id>/. Python kept all covers in images/, which is slow to search with many games.

// Cover file name of each game that has one
M_DICT_DEF2(images_covers, game_id_t, M_OPL_game_id_t(), m_string_t, M_STRING_OPLIST)
#define M_OPL_images_covers_t() M_DICT_OPLIST(images_covers, M_OPL_game_id_t(), M_STRING_OPLIST)

// Caller frees the paths
plat_path_t* images_cover_dir(plat_path_t* images_dir, game_id_t id);
plat_path_t* images_previews_dir(plat_path_t* images_dir, game_id_t id);

// Moves covers from Python's layout, idempotent so an interrupted migration resumes. Python's
// texture caches are deleted when the game still has its image, with Python's compress replace
// setting they can be the only copy. Returns how many covers were moved.
size_t images_migrate(plat_path_t* images_dir);

// For when a game changes id
void images_game_move(plat_path_t* images_dir, game_id_t old_id, game_id_t new_id);

// Cover with its caches, and previews unless cover only, like Python
void images_game_delete(plat_path_t* images_dir, game_id_t id, bool cover_only);

// Finds the cover of every game, a cache only if it's the only copy
void images_scan(plat_path_t* images_dir, images_covers_t covers);

// Replaces the cover and its caches, none if size is 0. Writes the cover name to out unless NULL,
// empty without one. False if it couldn't be written.
bool images_set_cover(
    plat_path_t* images_dir,
    game_id_t id,
    const void* data,
    size_t size,
    m_string_ptr out);

// Texture compressed caches, named after their format like Python's <id>.bc7.ktx.zst
void images_cache_name(game_id_t id, tex_compress_t format, char* out, size_t size);
bool images_is_cache(const char* name);
// Python's <id>.bc7.ktx.zst and <id>.astc.ktx.zst, used when they're the only copy
bool images_is_python_cache(const char* name);

// Deletes every file of the cover but keep, for compress replace
void images_keep_only(plat_path_t* images_dir, game_id_t id, const char* keep);

// Texture compression is in the tex format, which can disable it for all
typedef struct {
    anim_compress_t anim_covers;
    anim_compress_t anim_previews;
    tex_compress_t tex;
    bool tex_covers;
    bool tex_previews;
} images_compress_settings_t;

typedef enum : uint8_t {
    IMAGES_COMPRESS_NONE,
    // To an AVIF replacing it
    IMAGES_COMPRESS_AV1,
    // To a texture cache next to it
    IMAGES_COMPRESS_TEXTURE,
} images_compress_kind_t;

// Whether its texture cache is used, animations as set for them and still images as enabled for
// covers or previews
bool images_compress_texture(
    bool animation,
    bool preview,
    const images_compress_settings_t* settings);
// What compressing a cover or preview file does with these settings, animation as found by
// images_file_is_animation(). Caches have nothing to compress from, AVIFs are already AV1.
images_compress_kind_t images_compress_kind(
    const char* name,
    bool animation,
    bool preview,
    const images_compress_settings_t* settings);
// Name of the AVIF that replaces a file, same name with the extension changed
void images_av1_name(const char* name, m_string_ptr out);

// Previews are named after the SHA1 of their url like Python, so changed urls don't reuse them
#define IMAGES_DIGEST_SIZE 41
void images_preview_digest(const char* url, char out[IMAGES_DIGEST_SIZE]);

// File name empty until downloaded
M_TUPLE_DEF2(images_preview, (url, m_string_t), (file, m_string_t))
#define M_OPL_images_preview_t() \
    M_TUPLE_OPLIST(images_preview, M_OPL_m_string_t(), M_OPL_m_string_t())
M_ARRAY_DEF(images_previews, images_preview_t, M_OPL_images_preview_t())
#define M_OPL_images_previews_t() M_ARRAY_OPLIST(images_previews, M_OPL_images_preview_t())

// Deletes the previews no longer in urls, then lists the http ones in order with their files,
// like Python
void images_previews_scan(
    plat_path_t* images_dir,
    game_id_t id,
    m_string_list_ptr urls,
    images_previews_t out);

// Texture compressed cache of a preview, named like the preview with its format like covers
void images_preview_cache_name(const char* file, tex_compress_t format, m_string_ptr out);
// Deletes every file of the preview but keep, for compress replace and AV1
void images_preview_keep_only(plat_path_t* images_dir, game_id_t id, const char* keep);

// Every downloaded preview of every game, as game id and file name, caches only if they're the
// only copy
M_TUPLE_DEF2(images_preview_file, (id, game_id_t), (file, m_string_t))
#define M_OPL_images_preview_file_t() \
    M_TUPLE_OPLIST(images_preview_file, M_OPL_game_id_t(), M_OPL_m_string_t())
M_ARRAY_DEF(images_preview_files, images_preview_file_t, M_OPL_images_preview_file_t())
#define M_OPL_images_preview_files_t() \
    M_ARRAY_OPLIST(images_preview_files, M_OPL_images_preview_file_t())
void images_previews_list(plat_path_t* images_dir, images_preview_files_t out);

// Writes out the file name unless NULL. False if it couldn't be written.
bool images_preview_save(
    plat_path_t* images_dir,
    game_id_t id,
    const char* url,
    const void* data,
    size_t size,
    m_string_ptr out);
