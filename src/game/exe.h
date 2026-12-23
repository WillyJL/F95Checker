#pragma once

#include <plat/plat.h>

#include "game.h"

// Like Python's is_uri(), a scheme followed by ://
bool game_exe_is_uri(const char* text);

// Like Python's clean_str(), only ASCII letters, digits and single spaces, & becomes and
void game_exe_clean_str(const char* text, m_string_ptr out);

// Like Python's difflib quick_ratio() of the lowercase strings, an upper bound of their similarity
float64_t game_exe_quick_ratio(const char* a, const char* b);

// Base is the default exe dir for this os, NULL or empty when unset. Executables are stored
// relative to it when they're inside it, and with forward slashes like Python's as_posix().

bool game_exe_is_absolute(const char* path);
// Where a stored executable is, URIs as they are
void game_exe_resolve(const char* executable, const char* base, m_string_ptr out);
// How a picked path is stored
void game_exe_normalize(const char* executable, const char* base, m_string_ptr out);
// Fills the game's executables_valids, and makes absolute ones inside base relative like Python.
// True if that changed the executables.
bool game_exe_validate(game_t* game, const char* base);
// Like Python's add_executable() without the installed version, false if it was already there
bool game_exe_add(game_t* game, const char* executable, const char* base);
// Index in the executables, or -1
int32_t game_exe_find(const game_t* game, const char* executable);
// Whether the stored executable at this index was found by the last validation
bool game_exe_valid(const game_t* game, size_t index);

// Like Python's _fuzzy_match_subdir(), the subfolder of where that best matches, or where itself
void game_exe_fuzzy_subdir(m_string_ptr where, const char* match, bool best_partial_match);
// Where the executable picker starts for this game, like Python looks for type, developer and name
// subfolders. Empty without base.
void game_exe_start_dir(const game_t* game, const char* base, m_string_ptr out);

// Like Python's shlex.split() without comments, false if a quote isn't closed
bool game_exe_split_args(const char* text, m_string_list_ptr out);
// Command line with each argument quoted when needed, like Python's shlex.join()
void game_exe_join_args(m_string_list_ptr args, m_string_ptr out);
// The game's own wrapper for this os, or the default one for its type, trimmed. Empty for none.
// The defaults are the settings' wrappers for this os, indexed by type.
void game_exe_wrapper(const game_t* game, const m_string_t* default_wrappers, m_string_ptr out);
// Arguments to launch exe with the wrapper, in place of %command% or appended, false if the wrapper
// can't be split
bool game_exe_wrapper_args(const char* wrapper, const char* exe, m_string_list_ptr out);
// For the launched timeline event, URIs without http(s):// and relative paths as they are
void game_exe_launched_name(const char* executable, const char* base, m_string_ptr out);
