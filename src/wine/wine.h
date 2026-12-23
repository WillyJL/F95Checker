#pragma once

#include <plat/plat.h>

// Wine and Proton runners for launching Windows games, like Python's wine module

M_TUPLE_DEF2(wine_runner, (name, m_string_t), (path, m_string_t))
#define M_OPL_wine_runner_t() M_TUPLE_OPLIST(wine_runner, M_OPL_m_string_t(), M_OPL_m_string_t())
M_ARRAY_DEF(wine_runner_array, wine_runner_t)
#define M_OPL_wine_runner_array_t() M_ARRAY_OPLIST(wine_runner_array, M_OPL_wine_runner_t())

static inline bool wine_is_supported() {
    return PLAT_OS == PLAT_OS_LINUX || PLAT_OS == PLAT_OS_MACOS;
}

typedef struct {
    // Like Python's Path.home() and the XDG_DATA_HOME and PATH variables, NULL when unset
    const char* home;
    const char* data_home;
    const char* path;
    // Steam installs or folders of runners, from the settings
    m_string_list_ptr extra_dirs;
} wine_discover_params_t;

// Blocking. Wine and Proton found on PATH, in Steam's compatibility tools and libraries, and in the
// extra folders, sorted by name. Later finds with the same name win, like Python.
void wine_discover(const wine_discover_params_t* params, wine_runner_array_ptr out);

// Where prefixes go, the configured folder or prefixes in the data folder
void wine_prefix_root(const char* configured, const char* data_dir, m_string_ptr out);
// A separate prefix for each name, like for each game type
void wine_prefix_for(const char* root, const char* name, m_string_ptr out);
// Wrapper command running %command% with the runner in the prefix, home for Proton's Steam path
void wine_build_wrapper(const char* runner, const char* prefix, const char* home, m_string_ptr out);
// Blocking. Creates the WINEPREFIX folders the wrapper uses.
void wine_ensure_prefix(const char* wrapper);
// Name of the runner the wrapper uses, NULL if it doesn't use one
const char* wine_match_runner(wine_runner_array_ptr runners, const char* wrapper);
