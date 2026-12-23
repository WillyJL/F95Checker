#define TEST_SUITE "game_exe"
#include "test.h"

#include "game/exe.h"
#include "game/game.h"

static void touch(plat_path_t* dir, const char* name) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    plat_path_write_raw(path, "", 0);
    plat_path_free(path);
}

static void mkdir_in(plat_path_t* dir, const char* name) {
    plat_path_t* path = plat_path_dup(dir);
    plat_path_join(path, name);
    plat_path_mkdir(path, true);
    plat_path_free(path);
}

TEST(is_uri) {
    CHECK(game_exe_is_uri("https://f95zone.to"));
    CHECK(game_exe_is_uri("steam://run/123"));
    CHECK(game_exe_is_uri("a+b-c.d://x"));
    CHECK(!game_exe_is_uri("1http://x"));
    CHECK(!game_exe_is_uri("/home/game.exe"));
    CHECK(!game_exe_is_uri("C:/game.exe"));
    CHECK(!game_exe_is_uri("http:/x"));
    CHECK(!game_exe_is_uri(""));
}

TEST(clean_str) {
    m_string_t out;
    m_string_init(out);
    game_exe_clean_str("  Tom & Jerry's   [Ren'Py] v1.0  ", out);
    m_string_t first;
    m_string_init_set(first, out);
    game_exe_clean_str("&&", out);
    m_string_t second;
    m_string_init_set(second, out);
    game_exe_clean_str("\xc3\xa9 \t é", out);
    m_string_t third;
    m_string_init_set(third, out);
    m_string_clear(out);

    CHECK_MSTR(first, "Tom and Jerrys RenPy v10");
    CHECK_MSTR(second, "andand");
    CHECK_MSTR(third, "");
    m_string_clear(first);
    m_string_clear(second);
    m_string_clear(third);
}

TEST(quick_ratio) {
    // Python: difflib.SequenceMatcher(None, a.lower(), b.lower()).quick_ratio()
    CHECK_FLOAT(game_exe_quick_ratio("", ""), 1.0);
    CHECK_FLOAT(game_exe_quick_ratio("abc", ""), 0.0);
    CHECK_FLOAT(game_exe_quick_ratio("Summer Memories", "summer memories"), 1.0);
    CHECK_FLOAT(game_exe_quick_ratio("abcd", "bcde"), 0.75);
    CHECK_FLOAT(game_exe_quick_ratio("aab", "abb"), 2.0 * 2.0 / 6.0);
}

#if PLAT_OS != PLAT_OS_WINDOWS
TEST(normalize) {
    m_string_t out;
    m_string_init(out);
    m_string_list_t results;
    m_string_list_init(results);
#define NORMALIZE(exe, base)            \
    game_exe_normalize(exe, base, out); \
    m_string_list_push_back(results, out)
    NORMALIZE("/games/RenPy/Game/game.sh", "/games");
    NORMALIZE("/games//RenPy/./Game/game.sh", "/games/");
    NORMALIZE("/gamesother/game.sh", "/games");
    NORMALIZE("/games", "/games");
    NORMALIZE("/other/game.sh", "/games");
    NORMALIZE("/games/game.sh", NULL);
    NORMALIZE("/games/game.sh", "");
    NORMALIZE("/games/game.sh", "/");
    NORMALIZE("https://example.com//a", "/games");
#undef NORMALIZE
    m_string_clear(out);

    const char* expected[] = {
        "RenPy/Game/game.sh",
        "RenPy/Game/game.sh",
        "/gamesother/game.sh",
        "/games",
        "/other/game.sh",
        "/games/game.sh",
        "/games/game.sh",
        "games/game.sh",
        "https://example.com//a",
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

TEST(resolve) {
    m_string_t relative;
    m_string_init(relative);
    game_exe_resolve("RenPy/game.sh", "/games/", relative);
    m_string_t absolute;
    m_string_init(absolute);
    game_exe_resolve("/other/game.sh", "/games", absolute);
    m_string_t no_base;
    m_string_init(no_base);
    game_exe_resolve("game.sh", NULL, no_base);
    m_string_t uri;
    m_string_init(uri);
    game_exe_resolve("steam://run/1", "/games", uri);

    CHECK_MSTR(relative, "/games/RenPy/game.sh");
    CHECK_MSTR(absolute, "/other/game.sh");
    CHECK_MSTR(no_base, "game.sh");
    CHECK_MSTR(uri, "steam://run/1");
    m_string_clear(relative);
    m_string_clear(absolute);
    m_string_clear(no_base);
    m_string_clear(uri);
}
#endif

TEST(validate) {
    plat_path_t* dir = test_temp_dir_init();
    mkdir_in(dir, "Game");
    touch(dir, "Game/game.sh");
    mkdir_in(dir, "Folder");
    const char* base = plat_path_cstr(dir);

    game_t* game = game_init();
    m_string_t path;
    m_string_init(path);
    m_string_printf(path, "%s/Game/game.sh", base);

    const char* exes[] = {NULL, "Missing/game.sh", "Folder", "steam://run/1"};
    m_string_list_push_back(game->executables, path);
    for(size_t i = 1; i < ARRAY_LEN(exes); i++) {
        m_string_t exe;
        m_string_init_set(exe, exes[i]);
        m_string_list_push_back(game->executables, exe);
        m_string_clear(exe);
    }

    // With a base, absolute ones inside it become relative and folders count
    const bool changed = game_exe_validate(game, base);
    const bool changed_again = game_exe_validate(game, base);
    m_string_t first;
    m_string_init_set(first, *m_string_list_front(game->executables));
    const bool valids[] = {
        game_exe_valid(game, 0),
        game_exe_valid(game, 1),
        game_exe_valid(game, 2),
        game_exe_valid(game, 3),
        game_exe_valid(game, 4),
    };
    const bool valid = game->executables_valid;

    // Without one, relative paths are from the working dir and folders don't count
    const bool changed_unset = game_exe_validate(game, NULL);
    const bool unset_folder = game_exe_valid(game, 2);
    const bool unset_uri = game_exe_valid(game, 3);

    m_string_list_reset(game->executables);
    game_exe_validate(game, base);
    const bool empty_valid = game->executables_valid;

    game_free(game);
    m_string_clear(path);
    test_temp_dir_free(dir);

    CHECK(changed);
    CHECK(!changed_again);
    CHECK_MSTR(first, "Game/game.sh");
    m_string_clear(first);
    CHECK(valids[0]);
    CHECK(!valids[1]);
    CHECK(valids[2]);
    CHECK(valids[3]);
    CHECK(!valids[4]);
    CHECK(!valid);
    CHECK(!changed_unset);
    CHECK(!unset_folder);
    CHECK(unset_uri);
    CHECK(empty_valid);
}

TEST(add) {
    plat_path_t* dir = test_temp_dir_init();
    const char* base = plat_path_cstr(dir);
    m_string_t path;
    m_string_init_printf(path, "%s/Game/game.sh", base);

    game_t* game = game_init();
    const bool added = game_exe_add(game, m_string_get_cstr(path), base);
    const bool added_again = game_exe_add(game, m_string_get_cstr(path), base);
    const bool added_relative = game_exe_add(game, "Game/game.sh", base);
    const bool added_uri = game_exe_add(game, "steam://run/1", base);
    const size_t count = m_string_list_size(game->executables);
    const int32_t found = game_exe_find(game, "Game/game.sh");
    const int32_t not_found = game_exe_find(game, m_string_get_cstr(path));
    game_free(game);
    m_string_clear(path);
    test_temp_dir_free(dir);

    CHECK(added);
    CHECK(!added_again);
    CHECK(!added_relative);
    CHECK(added_uri);
    CHECK_INT(count, 2);
    CHECK_INT(found, 0);
    CHECK_INT(not_found, -1);
}

TEST(start_dir) {
    plat_path_t* dir = test_temp_dir_init();
    mkdir_in(dir, "RenPy/Some Dev/Tom and Jerrys Adventure v1");
    mkdir_in(dir, "RenPy/Some Dev/Other");
    mkdir_in(dir, "Unity/Developr/Game Collection Part");
    mkdir_in(dir, "Unity/Developr/Game Collection Part 2");
    mkdir_in(dir, "Unity/Developr/Gam");
    mkdir_in(dir, "Others/Dev");
    const char* base = plat_path_cstr(dir);

    game_t* game = game_init();
    m_string_t out;
    m_string_init(out);
    m_string_list_t results;
    m_string_list_init(results);

    // Exact clean type and developer, then the only partial match of the clean name
    game->type = GAME_TYPE_RENPY;
    m_string_set(game->developer, "Some Dev");
    m_string_set(game->name, "Tom & Jerry's Adventure");
    game_exe_start_dir(game, base, out);
    m_string_list_push_back(results, out);

    // Developer by similarity, name has two partial matches so the most similar one it is
    game->type = GAME_TYPE_UNITY;
    m_string_set(game->developer, "Developer");
    m_string_set(game->name, "Game Collection");
    game_exe_start_dir(game, base, out);
    m_string_list_push_back(results, out);

    // Nothing similar enough stays put
    game->type = GAME_TYPE_HTML;
    game_exe_start_dir(game, base, out);
    m_string_list_push_back(results, out);

    game_exe_start_dir(game, NULL, out);
    m_string_list_push_back(results, out);

    game_free(game);
    m_string_clear(out);

    m_string_t expected[4];
    m_string_init_printf(expected[0], "%s/RenPy/Some Dev/Tom and Jerrys Adventure v1", base);
    m_string_init_printf(expected[1], "%s/Unity/Developr/Game Collection Part", base);
    m_string_init_printf(expected[2], "%s", base);
    m_string_init(expected[3]);
#if PLAT_OS == PLAT_OS_WINDOWS
    for(size_t i = 0; i < ARRAY_LEN(expected); i++) {
        m_string_replace_all_cstr(expected[i], "/", "\\");
    }
#endif
    size_t i = 0;
    bool all = true;
    for each(m_string_t*, result, m_string_list_t, results) {
        if(!m_string_equal_p(*result, expected[i])) {
            test_fail(__FILE__, __LINE__, "%zu: %s", i, m_string_get_cstr(*result));
            all = false;
        }
        m_string_clear(expected[i]);
        i++;
    }
    m_string_list_clear(results);
    test_temp_dir_free(dir);
    CHECK(all);
}
