#define TEST_SUITE "wine"
#include "test.h"

#include "wine/wine.h"

#if PLAT_OS != PLAT_OS_WINDOWS

#include <sys/stat.h>
#include <unistd.h>

static void touch(plat_path_t* dir, const char* name, bool executable) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    plat_path_t* parent = plat_path_dup(path);
    plat_path_parent(parent);
    plat_path_mkdir(parent, true);
    plat_path_free(parent);
    plat_path_write_raw(path, "", 0);
    chmod(plat_path_cstr(path), executable ? 0755 : 0644);
    plat_path_free(path);
}

TEST(discover) {
    plat_path_t* home = test_temp_dir_init();
    const char* h = plat_path_cstr(home);
    touch(home, ".local/share/Steam/compatibilitytools.d/GE-Proton9/proton", false);
    touch(home, ".local/share/Steam/compatibilitytools.d/NotARunner/readme", false);
    touch(home, ".local/share/Steam/steamapps/common/Proton 8.0/proton", false);
    touch(home, ".local/share/Steam/Root Wine/bin", false);
    touch(home, ".local/share/Steam/Root Wine/wine", false);
    touch(home, "Library/steamapps/common/Proton Experimental/proton", false);
    touch(home, "bin/wine", true);
    touch(home, "bin/proton-ge", false);
    touch(home, "Extra/GE-Proton9/proton", false);
    touch(home, "Extra/Lutris/wine", false);
    // Same Steam through a symlink is only scanned once
    plat_path_t* dot_steam = plat_path_dup(home);
    plat_path_join(dot_steam, ".steam");
    plat_path_mkdir(dot_steam, true);
    plat_path_join(dot_steam, "root");
    m_string_t target;
    m_string_init_printf(target, "%s/.local/share/Steam", h);
    symlink(m_string_get_cstr(target), plat_path_cstr(dot_steam));
    plat_path_free(dot_steam);
    m_string_t vdf;
    m_string_init_printf(
        vdf,
        "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"%s/Library\"\n\t}\n\t\"1\"\n\t{\n"
        "\t\t\"path\"\t\t\"%s/Gone\"\n\t}\n}\n",
        h,
        h);
    plat_path_t* vdf_path = plat_path_dup(home);
    plat_path_join(vdf_path, ".local/share/Steam/steamapps/libraryfolders.vdf");
    plat_path_write_raw(vdf_path, m_string_get_cstr(vdf), m_string_size(vdf));
    plat_path_free(vdf_path);
    m_string_clear(vdf);

    m_string_t path_env;
    m_string_init_printf(path_env, "/nonexistent::%s/bin", h);
    m_string_list_t extra;
    m_string_list_init(extra);
    m_string_printf(*m_string_list_push_back_new(extra), "%s/Extra", h);
    wine_runner_array_t runners;
    wine_runner_array_init(runners);
    wine_discover(
        &(wine_discover_params_t){
            .home = h,
            .data_home = NULL,
            .path = m_string_get_cstr(path_env),
            .extra_dirs = extra,
        },
        runners);

    m_string_t found;
    m_string_init(found);
    for each(wine_runner_t*, runner, wine_runner_array_t, runners) {
        const char* path = m_string_get_cstr((*runner)->path);
        const char* relative = strstr(path, "/Extra/") != NULL ? strstr(path, "/Extra/") :
                               strstr(path, "/bin/") != NULL   ? strstr(path, "/bin/") :
                                                                 strrchr(path, '/');
        m_string_cat_printf(found, "[%s:%s]", m_string_get_cstr((*runner)->name), relative);
    }
    m_string_t matched;
    m_string_init_printf(matched, "env WINEPREFIX=/p %s/Extra/Lutris/wine %%command%%", h);
    const char* match = wine_match_runner(runners, m_string_get_cstr(matched));
    const bool no_match = wine_match_runner(runners, "gamemoderun %command%") == NULL &&
                          wine_match_runner(runners, "") == NULL;
    m_string_t match_name;
    m_string_init_set(match_name, match != NULL ? match : "");

    wine_runner_array_clear(runners);
    m_string_list_clear(extra);
    m_string_clear(path_env);
    m_string_clear(target);
    m_string_clear(matched);
    test_temp_dir_free(home);

    CHECK_MSTR(
        found,
        "[GE-Proton9:/Extra/GE-Proton9/proton][Lutris:/Extra/Lutris/wine][Proton 8.0:/proton]"
        "[Proton Experimental:/proton][Root Wine:/wine][System Wine:/bin/wine]");
    CHECK_MSTR(match_name, "Lutris");
    CHECK(no_match);
    m_string_clear(found);
    m_string_clear(match_name);
}

TEST(wrappers_and_prefixes) {
    m_string_t out;
    m_string_init(out);
    m_string_list_t results;
    m_string_list_init(results);
    wine_prefix_root("  ", "/data", out);
    m_string_list_push_back(results, out);
    wine_prefix_root(" /games/prefixes ", "/data", out);
    m_string_list_push_back(results, out);
    wine_prefix_for("/data/prefixes", "Ren'Py", out);
    m_string_list_push_back(results, out);
    wine_build_wrapper(
        "/home/u/.steam/root/compatibilitytools.d/GE-Proton9/proton",
        "/data/prefixes/RenPy",
        "/home/u",
        out);
    m_string_list_push_back(results, out);
    wine_build_wrapper("/usr/bin/wine", "/p x/Unreal Eng", "/home/u", out);
    m_string_list_push_back(results, out);
    wine_build_wrapper("/usr/bin/other", "/p", "/home/u", out);
    m_string_list_push_back(results, out);
    m_string_clear(out);

    // Python: shlex.join() of the same arguments
    const char* expected[] = {
        "/data/prefixes",
        "/games/prefixes",
        "/data/prefixes/RenPy",
        "env WINEPREFIX=/data/prefixes/RenPy STEAM_COMPAT_DATA_PATH=/data/prefixes/RenPy "
        "STEAM_COMPAT_CLIENT_INSTALL_PATH=/home/u/.steam/root "
        "/home/u/.steam/root/compatibilitytools.d/GE-Proton9/proton run %command%",
        "env 'WINEPREFIX=/p x/Unreal Eng' /usr/bin/wine %command%",
        "%command%",
    };
    size_t i = 0;
    bool all = true;
    for each(m_string_t*, result, m_string_list_t, results) {
        if(i >= ARRAY_LEN(expected) || !m_string_equal_cstr_p(*result, expected[i])) {
            test_fail(__FILE__, __LINE__, "%zu: %s", i, m_string_get_cstr(*result));
            all = false;
        }
        i++;
    }
    m_string_list_clear(results);
    CHECK(all);
    CHECK_INT(i, ARRAY_LEN(expected));
}

TEST(ensure_prefix) {
    plat_path_t* dir = test_temp_dir_init();
    m_string_t wrapper;
    m_string_init_printf(
        wrapper,
        "env 'WINEPREFIX=%s/a b/c' WINEPREFIX= /usr/bin/wine %%command%%",
        plat_path_cstr(dir));
    wine_ensure_prefix(m_string_get_cstr(wrapper));
    wine_ensure_prefix("'unclosed");
    plat_path_t* prefix = plat_path_dup(dir);
    plat_path_join(prefix, "a b/c");
    const bool created = plat_path_is_dir(prefix);
    plat_path_free(prefix);
    m_string_clear(wrapper);
    test_temp_dir_free(dir);
    CHECK(created);
}

#endif
