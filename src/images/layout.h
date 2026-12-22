#pragma once

#include <plat/plat.h>

#include "game/game.h"

// Covers are in images/<id>/<id>.<ext>, with their caches next to them, and previews in
// images/previews/<id>/. Python kept all covers in images/, which is slow to search with many games.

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
