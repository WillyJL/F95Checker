#include "wine.h"

#include <SDL3/SDL.h>

#include "game/exe.h"

#define WINE_PREFIX_VAR "WINEPREFIX="

static bool wine_is_dir(const char* path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

static bool wine_is_file(const char* path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

static void wine_found(wine_runner_array_ptr found, const char* name, const char* path) {
    for each(wine_runner_t*, runner, wine_runner_array_t, found) {
        if(m_string_equal_cstr_p((*runner)->name, name)) {
            m_string_set((*runner)->path, path);
            return;
        }
    }
    wine_runner_t* runner = wine_runner_array_push_new(found);
    m_string_set((*runner)->name, name);
    m_string_set((*runner)->path, path);
}

// Like shutil.which()
static bool wine_which(const char* path_env, const char* name, m_string_ptr out) {
    if(path_env == NULL) return false;
    const char* dir = path_env;
    while(true) {
        const char* end = strchr(dir, ':');
        const size_t len = end != NULL ? (size_t)(end - dir) : strlen(dir);
        if(len > 0) {
            m_string_printf(out, "%.*s/%s", (int)len, dir, name);
            plat_path_t* path = plat_path_init(m_string_get_cstr(out));
            const bool found = wine_is_file(m_string_get_cstr(out)) &&
                               plat_path_is_executable(path);
            plat_path_free(path);
            if(found) return true;
        }
        if(end == NULL) return false;
        dir = end + 1;
    }
}

static SDL_EnumerationResult wine_list_dirs(void* userdata, const char* dirname, const char* fname) {
    m_string_list_ptr dirs = userdata;
    m_string_t path;
    m_string_init_printf(path, "%s%s", dirname, fname);
    if(wine_is_dir(m_string_get_cstr(path))) {
        m_string_list_push_back(dirs, path);
    }
    m_string_clear(path);
    return SDL_ENUM_CONTINUE;
}

static int wine_cmp_strings(const void* a, const void* b) {
    return strcmp(*(const char* const*)a, *(const char* const*)b);
}

static void wine_scan_parent(const char* parent, wine_runner_array_ptr found) {
    if(!wine_is_dir(parent)) return;
    m_string_list_t dirs;
    m_string_list_init(dirs);
    SDL_EnumerateDirectory(parent, wine_list_dirs, dirs);
    const size_t count = m_string_list_size(dirs);
    const char** sorted = malloc(MAX(count, 1) * sizeof(char*));
    size_t i = 0;
    for each(m_string_t*, dir, m_string_list_t, dirs) {
        sorted[i++] = m_string_get_cstr(*dir);
    }
    qsort(sorted, count, sizeof(char*), wine_cmp_strings);
    m_string_t runner;
    m_string_init(runner);
    for(i = 0; i < count; i++) {
        const char* name = strrchr(sorted[i], '/');
        name = name != NULL ? name + 1 : sorted[i];
        m_string_printf(runner, "%s/wine", sorted[i]);
        if(wine_is_file(m_string_get_cstr(runner))) {
            wine_found(found, name, m_string_get_cstr(runner));
            continue;
        }
        m_string_printf(runner, "%s/proton", sorted[i]);
        if(wine_is_file(m_string_get_cstr(runner))) {
            wine_found(found, name, m_string_get_cstr(runner));
        }
    }
    m_string_clear(runner);
    free(sorted);
    m_string_list_clear(dirs);
}

// Like Python's _libraries(), the root and the existing library paths it lists
static void wine_libraries(const char* root, m_string_list_ptr out) {
    m_string_set_cstr(*m_string_list_push_back_new(out), root);
    plat_path_t* vdf = plat_path_init(root);
    plat_path_join(vdf, "steamapps/libraryfolders.vdf");
    m_string_t content;
    m_string_init(content);
    if(plat_path_is_file(vdf) && plat_path_read_text(vdf, content)) {
        // "path"\s*"([^"]+)"
        const char* c = m_string_get_cstr(content);
        while((c = strstr(c, "\"path\"")) != NULL) {
            c += 6;
            const char* value = c;
            while(isspace((unsigned char)*value))
                value++;
            if(*value != '"') continue;
            value++;
            const char* end = strchr(value, '"');
            if(end == NULL) break;
            if(end > value) {
                m_string_t path;
                m_string_init_printf(path, "%.*s", (int)(end - value), value);
                if(wine_is_dir(m_string_get_cstr(path))) m_string_list_push_back(out, path);
                m_string_clear(path);
            }
            c = end + 1;
        }
    }
    m_string_clear(content);
    plat_path_free(vdf);
}

static void wine_scan_root(
    const char* root_path,
    m_string_list_ptr seen,
    wine_runner_array_ptr found) {
    if(!wine_is_dir(root_path)) return;
#if PLAT_OS == PLAT_OS_WINDOWS
    // Not supported there, see wine_is_supported()
    char* resolved = NULL;
#else
    char* resolved = realpath(root_path, NULL);
#endif
    if(resolved == NULL) return;
    for each(m_string_t*, done, m_string_list_t, seen) {
        if(m_string_equal_cstr_p(*done, resolved)) {
            free(resolved);
            return;
        }
    }
    m_string_set_cstr(*m_string_list_push_back_new(seen), resolved);

    m_string_t parent;
    m_string_init_printf(parent, "%s/compatibilitytools.d", resolved);
    wine_scan_parent(m_string_get_cstr(parent), found);
    m_string_list_t libraries;
    m_string_list_init(libraries);
    wine_libraries(resolved, libraries);
    for each(m_string_t*, library, m_string_list_t, libraries) {
        m_string_printf(parent, "%s/steamapps/common", m_string_get_cstr(*library));
        wine_scan_parent(m_string_get_cstr(parent), found);
    }
    m_string_list_clear(libraries);
    wine_scan_parent(resolved, found);
    m_string_clear(parent);
    free(resolved);
}

static int wine_cmp_runners(const void* a, const void* b) {
    const wine_runner_t* x = a;
    const wine_runner_t* y = b;
    return strcmp(m_string_get_cstr((*x)->name), m_string_get_cstr((*y)->name));
}

void wine_discover(const wine_discover_params_t* params, wine_runner_array_ptr out) {
    wine_runner_array_reset(out);
    m_string_t path;
    m_string_init(path);
    if(wine_which(params->path, "wine", path)) {
        wine_found(out, "System Wine", m_string_get_cstr(path));
    }
    if(wine_which(params->path, "proton-ge", path)) {
        wine_found(out, "System Proton-GE", m_string_get_cstr(path));
    }

    const char* home = params->home != NULL ? params->home : "";
    m_string_list_t roots;
    m_string_list_init(roots);
    m_string_printf(*m_string_list_push_back_new(roots), "%s/.steam/root", home);
    m_string_printf(*m_string_list_push_back_new(roots), "%s/.steam/steam", home);
    if(params->data_home != NULL && params->data_home[0] != '\0') {
        m_string_printf(*m_string_list_push_back_new(roots), "%s/Steam", params->data_home);
    } else {
        m_string_printf(*m_string_list_push_back_new(roots), "%s/.local/share/Steam", home);
    }
    m_string_printf(
        *m_string_list_push_back_new(roots),
        "%s/.var/app/com.valvesoftware.Steam/data/Steam",
        home);
    m_string_printf(
        *m_string_list_push_back_new(roots),
        "%s/snap/steam/common/.local/share/Steam",
        home);
    if(params->extra_dirs != NULL) {
        for each(m_string_t*, dir, m_string_list_t, params->extra_dirs) {
            m_string_list_push_back(roots, *dir);
        }
    }

    m_string_list_t seen;
    m_string_list_init(seen);
    for each(m_string_t*, root, m_string_list_t, roots) {
        if(m_string_empty_p(*root)) continue;
        wine_scan_root(m_string_get_cstr(*root), seen, out);
    }
    m_string_list_clear(seen);
    m_string_list_clear(roots);
    m_string_clear(path);

    if(!wine_runner_array_empty_p(out)) {
        qsort(
            wine_runner_array_get(out, 0),
            wine_runner_array_size(out),
            sizeof(wine_runner_t),
            wine_cmp_runners);
    }
}

void wine_prefix_root(const char* configured, const char* data_dir, m_string_ptr out) {
    m_string_set(out, configured != NULL ? configured : "");
    m_string_strim(out);
    if(m_string_empty_p(out)) m_string_printf(out, "%s/prefixes", data_dir);
}

void wine_prefix_for(const char* root, const char* name, m_string_ptr out) {
    m_string_t clean;
    m_string_init(clean);
    game_exe_clean_str(name, clean);
    m_string_printf(out, "%s/%s", root, m_string_get_cstr(clean));
    m_string_clear(clean);
}

void wine_build_wrapper(const char* runner, const char* prefix, const char* home, m_string_ptr out) {
    const char* name = strrchr(runner, '/');
    name = name != NULL ? name + 1 : runner;
    m_string_list_t args;
    m_string_list_init(args);
    if(strcmp(name, "wine") == 0) {
        m_string_set_cstr(*m_string_list_push_back_new(args), "env");
        m_string_printf(*m_string_list_push_back_new(args), "WINEPREFIX=%s", prefix);
        m_string_set_cstr(*m_string_list_push_back_new(args), runner);
        m_string_set_cstr(*m_string_list_push_back_new(args), "%command%");
    } else if(strcmp(name, "proton") == 0 || strcmp(name, "proton-ge") == 0) {
        m_string_set_cstr(*m_string_list_push_back_new(args), "env");
        m_string_printf(*m_string_list_push_back_new(args), "WINEPREFIX=%s", prefix);
        m_string_printf(*m_string_list_push_back_new(args), "STEAM_COMPAT_DATA_PATH=%s", prefix);
        m_string_printf(
            *m_string_list_push_back_new(args),
            "STEAM_COMPAT_CLIENT_INSTALL_PATH=%s/.steam/root",
            home);
        m_string_set_cstr(*m_string_list_push_back_new(args), runner);
        m_string_set_cstr(*m_string_list_push_back_new(args), "run");
        m_string_set_cstr(*m_string_list_push_back_new(args), "%command%");
    } else {
        m_string_set_cstr(*m_string_list_push_back_new(args), "%command%");
    }
    game_exe_join_args(args, out);
    m_string_list_clear(args);
}

void wine_ensure_prefix(const char* wrapper) {
    m_string_list_t args;
    m_string_list_init(args);
    if(game_exe_split_args(wrapper, args)) {
        for each(m_string_t*, arg, m_string_list_t, args) {
            if(!m_string_start_with_str_p(*arg, WINE_PREFIX_VAR)) continue;
            const char* dir = m_string_get_cstr(*arg) + strlen(WINE_PREFIX_VAR);
            if(dir[0] == '\0') continue;
            plat_path_t* path = plat_path_init(dir);
            plat_path_mkdir(path, true);
            plat_path_free(path);
        }
    }
    m_string_list_clear(args);
}

const char* wine_match_runner(wine_runner_array_ptr runners, const char* wrapper) {
    if(wrapper == NULL || wrapper[0] == '\0') return NULL;
    for each(wine_runner_t*, runner, wine_runner_array_t, runners) {
        if(strstr(wrapper, m_string_get_cstr((*runner)->path)) != NULL) {
            return m_string_get_cstr((*runner)->name);
        }
    }
    return NULL;
}
