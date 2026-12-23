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

static void join_list(m_string_list_ptr list, m_string_ptr out) {
    m_string_reset(out);
    for each(m_string_t*, item, m_string_list_t, list) {
        m_string_cat_printf(out, "[%s]", m_string_get_cstr(*item));
    }
}

TEST(split_args) {
    // Python: shlex.split()
    m_string_list_t args;
    m_string_list_init(args);
    m_string_t joined[4];
    bool ok[4];
    const char* inputs[] = {
        "gamemoderun  %command% -x",
        "a\\ b \"c \\\"d\\\" \\e\" 'f\\g' h\"\"i ''",
        "\"open",
        "end\\\\",
    };
    for(size_t i = 0; i < ARRAY_LEN(inputs); i++) {
        ok[i] = game_exe_split_args(inputs[i], args);
        m_string_init(joined[i]);
        join_list(args, joined[i]);
    }
    m_string_list_clear(args);

    CHECK(ok[0]);
    CHECK_MSTR(joined[0], "[gamemoderun][%command%][-x]");
    CHECK(ok[1]);
    CHECK_MSTR(joined[1], "[a b][c \"d\" \\e][f\\g][hi][]");
    CHECK(!ok[2]);
    CHECK_MSTR(joined[2], "");
    CHECK(ok[3]);
    CHECK_MSTR(joined[3], "[end\\]");
    for(size_t i = 0; i < ARRAY_LEN(joined); i++) {
        m_string_clear(joined[i]);
    }
}

TEST(join_args) {
    // Python: shlex.join()
    m_string_list_t args;
    m_string_list_init(args);
    const char* items[] = {"a b", "", "it's", "x=1,y@z/.-_%+:"};
    for(size_t i = 0; i < ARRAY_LEN(items); i++) {
        m_string_t item;
        m_string_init_set(item, items[i]);
        m_string_list_push_back(args, item);
        m_string_clear(item);
    }
    m_string_t out;
    m_string_init(out);
    game_exe_join_args(args, out);
    m_string_list_clear(args);

    CHECK_MSTR(out, "'a b' '' 'it'\"'\"'s' x=1,y@z/.-_%+:");
    m_string_clear(out);
}

TEST(wrapper) {
    game_t* game = game_init();
    game->type = GAME_TYPE_RENPY;
    m_string_t defaults[_GAME_TYPE_MAX];
    for(size_t i = 0; i < _GAME_TYPE_MAX; i++) {
        m_string_init(defaults[i]);
    }
    m_string_set(defaults[GAME_TYPE_RENPY], "  gamemoderun ");
    m_string_t out;
    m_string_init(out);
    m_string_list_t args;
    m_string_list_init(args);

    game_exe_wrapper(game, defaults, out);
    m_string_t type_default;
    m_string_init_set(type_default, out);
    m_string_set(game->launch_wrapper[PLAT_OS], " \t");
    game_exe_wrapper(game, defaults, out);
    m_string_t blank_own;
    m_string_init_set(blank_own, out);
    m_string_set(game->launch_wrapper[PLAT_OS], " env A=1 %command% --x=%command% ");
    game_exe_wrapper(game, defaults, out);
    m_string_t own;
    m_string_init_set(own, out);
    game->type = (game_type_t)7;
    m_string_reset(game->launch_wrapper[PLAT_OS]);
    game_exe_wrapper(game, defaults, out);
    m_string_t invalid_type;
    m_string_init_set(invalid_type, out);

    game_exe_wrapper_args(m_string_get_cstr(own), "/a b/game.sh", args);
    m_string_t replaced;
    m_string_init(replaced);
    join_list(args, replaced);
    game_exe_wrapper_args("gamemoderun", "/a b/game.sh", args);
    m_string_t appended;
    m_string_init(appended);
    join_list(args, appended);
    const bool unclosed = game_exe_wrapper_args("'", "game.sh", args);

    game_free(game);
    for(size_t i = 0; i < _GAME_TYPE_MAX; i++) {
        m_string_clear(defaults[i]);
    }
    m_string_clear(out);
    m_string_list_clear(args);

    CHECK_MSTR(type_default, "gamemoderun");
    CHECK_MSTR(blank_own, "gamemoderun");
    CHECK_MSTR(own, "env A=1 %command% --x=%command%");
    CHECK_MSTR(invalid_type, "");
    CHECK_MSTR(replaced, "[env][A=1][/a b/game.sh][--x=/a b/game.sh]");
    CHECK_MSTR(appended, "[gamemoderun][/a b/game.sh]");
    CHECK(!unclosed);
    m_string_clear(type_default);
    m_string_clear(blank_own);
    m_string_clear(own);
    m_string_clear(invalid_type);
    m_string_clear(replaced);
    m_string_clear(appended);
}

#if PLAT_OS != PLAT_OS_WINDOWS
TEST(launched_name) {
    m_string_t out;
    m_string_init(out);
    m_string_list_t names;
    m_string_list_init(names);
    game_exe_launched_name("https://example.com/game", "/games", out);
    m_string_list_push_back(names, out);
    game_exe_launched_name("steam://run/1", NULL, out);
    m_string_list_push_back(names, out);
    game_exe_launched_name("RenPy/Game/game.sh", "/games", out);
    m_string_list_push_back(names, out);
    game_exe_launched_name("/other/Game/game.sh", "/games", out);
    m_string_list_push_back(names, out);
    game_exe_launched_name("RenPy/Game/", NULL, out);
    m_string_list_push_back(names, out);
    join_list(names, out);
    m_string_list_clear(names);

    CHECK_MSTR(out, "[example.com/game][steam://run/1][RenPy/Game/game.sh][game.sh][Game]");
    m_string_clear(out);
}
#endif
