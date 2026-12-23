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

// Writes out the file name unless NULL. False if it couldn't be written.
bool images_preview_save(
    plat_path_t* images_dir,
    game_id_t id,
    const char* url,
    const void* data,
    size_t size,
    m_string_ptr out);
