#define TEST_SUITE "game_index"
#include "test.h"

#include "game/game.h"

typedef struct {
    game_ptr_dict_t games;
    tab_list_t tabs;
    game_index_t index;
} fixture_t;

static void fixture_init(fixture_t* f) {
    game_ptr_dict_init(f->games);
    tab_list_init(f->tabs);
    game_index_init(f->index);
}

static void fixture_free(fixture_t* f) {
    game_index_clear(f->index);
    tab_list_clear(f->tabs);
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, f->games) {
        game_free(pair->value);
    }
    game_ptr_dict_clear(f->games);
}

static game_t* fixture_add_game(fixture_t* f, game_id_t id, const char* name) {
    game_t* game = game_init();
    game->id = id;
    game->custom = false;
    m_string_set(game->name, name);
    game->type = GAME_TYPE_RENPY;
    game->status = GAME_STATUS_NORMAL;
    game->added_on = 0;
    game->last_updated = 0;
    game->last_launched = 0;
    game->score = 0;
    game->votes = 0;
    game->rating = 0;
    game->archived = false;
    game->tab = NULL;
    game_ptr_dict_set_at(f->games, id, game);
    return game;
}

static tab_ptr fixture_add_tab(fixture_t* f, tab_id_t id) {
    tab_t tab;
    tab_init(tab);
    tab->id = id;
    tab_list_push_back_move(f->tabs, &tab);
    return *tab_list_back(f->tabs);
}

static void fixture_rebuild(fixture_t* f, const game_sort_spec_t* specs, size_t count) {
    game_index_rebuild(f->index, specs, count, f->games, f->tabs, NULL);
}

// Ids of a tab's games in index order, as a string like "3,1,2" for easy comparison
static const char* fixture_ids(fixture_t* f, tab_id_t tab_id) {
    static char buf[4096];
    buf[0] = '\0';
    game_ptr_array_t* array = game_index_get(f->index, tab_id);
    if(array == NULL) return "<missing>";
    for each(game_ptr*, game, game_ptr_array_t, *array) {
        const size_t len = strlen(buf);
        snprintf(&buf[len], sizeof(buf) - len, "%s%d", len ? "," : "", (*game)->id);
    }
    return buf;
}

TEST(sort_empty) {
    fixture_t f;
    fixture_init(&f);
    fixture_add_tab(&f, 5);
    const game_sort_spec_t specs[] = {{GAME_SORT_KEY_NAME, true}};
    fixture_rebuild(&f, specs, ARRAY_LEN(specs));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "");
    CHECK_STR(fixture_ids(&f, 5), "");
    fixture_free(&f);
}

TEST(sort_name) {
    fixture_t f;
    fixture_init(&f);
    fixture_add_game(&f, 1, "banana");
    fixture_add_game(&f, 2, "Apple");
    fixture_add_game(&f, 3, "cherry");

    const game_sort_spec_t asc[] = {{GAME_SORT_KEY_NAME, true}};
    fixture_rebuild(&f, asc, ARRAY_LEN(asc));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "2,1,3");

    const game_sort_spec_t desc[] = {{GAME_SORT_KEY_NAME, false}};
    fixture_rebuild(&f, desc, ARRAY_LEN(desc));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "3,1,2");

    fixture_free(&f);
}

TEST(sort_numeric_keys) {
    fixture_t f;
    fixture_init(&f);
    fixture_add_game(&f, 1, "a")->rating = 3.5;
    fixture_add_game(&f, 2, "b")->rating = 5;
    fixture_add_game(&f, 3, "c")->rating = 0.5;

    const game_sort_spec_t rating_desc[] = {{GAME_SORT_KEY_RATING, false}};
    fixture_rebuild(&f, rating_desc, ARRAY_LEN(rating_desc));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "2,1,3");

    (*game_ptr_dict_get(f.games, 1))->last_updated = 300;
    (*game_ptr_dict_get(f.games, 2))->last_updated = 100;
    (*game_ptr_dict_get(f.games, 3))->last_updated = 200;
    const game_sort_spec_t updated_asc[] = {{GAME_SORT_KEY_LAST_UPDATED, true}};
    fixture_rebuild(&f, updated_asc, ARRAY_LEN(updated_asc));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "2,3,1");

    fixture_free(&f);
}

// Specs are in priority order: first spec decides, later ones break ties
TEST(sort_multi_key) {
    fixture_t f;
    fixture_init(&f);
    // Enough games that an unstable sort would very likely scramble ties
    for(game_id_t id = 1; id <= 200; id++) {
        char name[16];
        snprintf(name, sizeof(name), "game %03d", (id * 37) % 200);
        game_t* game = fixture_add_game(&f, id, name);
        m_string_printf(game->developer, "dev %d", id % 3);
    }

    const game_sort_spec_t specs[] = {
        {GAME_SORT_KEY_DEVELOPER, false},
        {GAME_SORT_KEY_NAME, true},
    };
    fixture_rebuild(&f, specs, ARRAY_LEN(specs));

    game_ptr_array_t* array = game_index_get(f.index, TAB_ID_NULL);
    CHECK(array != NULL);
    CHECK_INT(game_ptr_array_size(*array), 200);
    for(size_t i = 1; i < game_ptr_array_size(*array); i++) {
        game_t* prev = *game_ptr_array_get(*array, i - 1);
        game_t* game = *game_ptr_array_get(*array, i);
        const int32_t dev_cmp = m_string_cmp(prev->developer, game->developer);
        CHECK(dev_cmp >= 0);
        if(dev_cmp == 0) {
            CHECK(m_string_cmp(prev->name, game->name) < 0);
        }
    }

    fixture_free(&f);
}

TEST(sort_notes_empty_last) {
    fixture_t f;
    fixture_init(&f);
    fixture_add_game(&f, 1, "a");
    m_string_set(fixture_add_game(&f, 2, "b")->notes, "zzz");
    fixture_add_game(&f, 3, "c");
    m_string_set(fixture_add_game(&f, 4, "d")->notes, "aaa");

    const game_sort_spec_t specs[] = {
        {GAME_SORT_KEY_NOTES, true},
        {GAME_SORT_KEY_NAME, true},
    };
    fixture_rebuild(&f, specs, ARRAY_LEN(specs));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "4,2,1,3");

    fixture_free(&f);
}

// Unchecked games always go first and archived games last, whatever the sort
TEST(sort_groups) {
    fixture_t f;
    fixture_init(&f);
    for(game_id_t id = 1; id <= 60; id++) {
        char name[16];
        snprintf(name, sizeof(name), "game %02d", id);
        game_t* game = fixture_add_game(&f, id, name);
        if(id % 5 == 0) game->type = GAME_TYPE_UNCHECKED;
        if(id % 3 == 0) game->archived = true;
    }

    const game_sort_spec_t specs[] = {{GAME_SORT_KEY_NAME, false}};
    fixture_rebuild(&f, specs, ARRAY_LEN(specs));

    game_ptr_array_t* array = game_index_get(f.index, TAB_ID_NULL);
    CHECK(array != NULL);
    CHECK_INT(game_ptr_array_size(*array), 60);
    // Groups: unchecked, unchecked archived, normal, archived; name descending in each
    int32_t prev_group = 0;
    game_t* prev = NULL;
    for each(game_ptr*, game, game_ptr_array_t, *array) {
        const bool unchecked = (*game)->type == GAME_TYPE_UNCHECKED;
        const int32_t group = (unchecked ? 0 : 2) + ((*game)->archived ? 1 : 0);
        CHECK(group >= prev_group);
        if(prev != NULL && group == prev_group) {
            CHECK(m_string_cmp(prev->name, (*game)->name) > 0);
        }
        prev_group = group;
        prev = *game;
    }

    fixture_free(&f);
}

TEST(tabs) {
    fixture_t f;
    fixture_init(&f);
    tab_ptr tab_a = fixture_add_tab(&f, 10);
    tab_ptr tab_b = fixture_add_tab(&f, 20);
    fixture_add_tab(&f, 30);
    fixture_add_game(&f, 1, "a")->tab = tab_b;
    fixture_add_game(&f, 2, "b");
    fixture_add_game(&f, 3, "c")->tab = tab_a;
    fixture_add_game(&f, 4, "d")->tab = tab_b;

    const game_sort_spec_t specs[] = {{GAME_SORT_KEY_NAME, true}};
    fixture_rebuild(&f, specs, ARRAY_LEN(specs));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "2");
    CHECK_STR(fixture_ids(&f, 10), "3");
    CHECK_STR(fixture_ids(&f, 20), "1,4");
    CHECK_STR(fixture_ids(&f, 30), "");
    CHECK_INT(game_index_size(f.index), 4);

    fixture_free(&f);
}

TEST(manual_sort) {
    fixture_t f;
    fixture_init(&f);
    game_t* a = fixture_add_game(&f, 1, "a");
    game_t* b = fixture_add_game(&f, 2, "b");
    game_t* c = fixture_add_game(&f, 3, "c");
    c->archived = true;

    game_ptr_array_t manual;
    game_ptr_array_init(manual);
    game_ptr_array_push_back(manual, c);
    game_ptr_array_push_back(manual, a);

    // Sort specs and groups are ignored, missing games get appended
    const game_sort_spec_t specs[] = {{GAME_SORT_KEY_NAME, true}};
    bool changed = game_index_rebuild(f.index, specs, ARRAY_LEN(specs), f.games, f.tabs, manual);
    CHECK(changed);
    CHECK_INT(game_ptr_array_size(manual), 3);
    CHECK(*game_ptr_array_get(manual, 2) == b);
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "3,1,2");

    changed = game_index_rebuild(f.index, specs, ARRAY_LEN(specs), f.games, f.tabs, manual);
    CHECK(!changed);
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "3,1,2");

    game_ptr_array_clear(manual);
    fixture_free(&f);
}

// Each tab's games are sorted on their own, whatever order they come in
TEST(tabs_sorted) {
    fixture_t f;
    fixture_init(&f);
    tab_ptr tab_a = fixture_add_tab(&f, 10);
    tab_ptr tab_b = fixture_add_tab(&f, 20);
    fixture_add_game(&f, 1, "f")->tab = tab_a;
    fixture_add_game(&f, 2, "e")->tab = tab_b;
    fixture_add_game(&f, 3, "d");
    fixture_add_game(&f, 4, "c")->tab = tab_a;
    fixture_add_game(&f, 5, "b")->tab = tab_b;
    fixture_add_game(&f, 6, "a");

    const game_sort_spec_t asc[] = {{GAME_SORT_KEY_NAME, true}};
    fixture_rebuild(&f, asc, ARRAY_LEN(asc));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "6,3");
    CHECK_STR(fixture_ids(&f, 10), "4,1");
    CHECK_STR(fixture_ids(&f, 20), "5,2");

    const game_sort_spec_t desc[] = {{GAME_SORT_KEY_NAME, false}};
    fixture_rebuild(&f, desc, ARRAY_LEN(desc));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "3,6");
    CHECK_STR(fixture_ids(&f, 10), "1,4");
    CHECK_STR(fixture_ids(&f, 20), "2,5");

    fixture_free(&f);
}

// Splitting into tabs keeps the manual order in each of them
TEST(manual_sort_tabs) {
    fixture_t f;
    fixture_init(&f);
    tab_ptr tab = fixture_add_tab(&f, 10);
    game_t* a = fixture_add_game(&f, 1, "a");
    game_t* b = fixture_add_game(&f, 2, "b");
    game_t* c = fixture_add_game(&f, 3, "c");
    game_t* d = fixture_add_game(&f, 4, "d");
    b->tab = tab;
    d->tab = tab;

    game_ptr_array_t manual;
    game_ptr_array_init(manual);
    game_ptr_array_push_back(manual, d);
    game_ptr_array_push_back(manual, c);
    game_ptr_array_push_back(manual, b);
    game_ptr_array_push_back(manual, a);

    const game_sort_spec_t specs[] = {{GAME_SORT_KEY_NAME, true}};
    game_index_rebuild(f.index, specs, ARRAY_LEN(specs), f.games, f.tabs, manual);
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "3,1");
    CHECK_STR(fixture_ids(&f, 10), "4,2");

    game_ptr_array_clear(manual);
    fixture_free(&f);
}

// Equal keys must not leave the order up to the sort algorithm
TEST(sort_ties_by_id) {
    fixture_t f;
    fixture_init(&f);
    fixture_add_game(&f, 3, "same");
    fixture_add_game(&f, 1, "same");
    fixture_add_game(&f, 2, "same");
    fixture_add_game(&f, 4, "other");

    const game_sort_spec_t specs[] = {{GAME_SORT_KEY_NAME, false}};
    fixture_rebuild(&f, specs, ARRAY_LEN(specs));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "1,2,3,4");
    fixture_rebuild(&f, NULL, 0);
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "1,2,3,4");

    fixture_free(&f);
}

TEST(sort_finished_installed) {
    fixture_t f;
    fixture_init(&f);
    const char* const games[][3] = {
        // version, finished, installed
        {"v2", "", ""},
        {"v2", "v2", "v2"},
        {"v2", "v1", "v2"},
        // Finished is compared to the version when not installed, otherwise to installed
        {"v2", "v2", ""},
        {"v2", "v1", "v1"},
    };
    for(size_t i = 0; i < ARRAY_LEN(games); i++) {
        game_t* game = fixture_add_game(&f, i + 1, "same");
        m_string_set(game->version, games[i][0]);
        m_string_set(game->finished, games[i][1]);
        m_string_set(game->installed, games[i][2]);
    }

    // Finished an older version, then finished this one, then not finished
    const game_sort_spec_t finished[] = {{GAME_SORT_KEY_FINISHED, true}};
    fixture_rebuild(&f, finished, ARRAY_LEN(finished));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "3,2,4,5,1");

    // Installed an older version, then installed this one, then not installed
    const game_sort_spec_t installed[] = {{GAME_SORT_KEY_INSTALLED, true}};
    fixture_rebuild(&f, installed, ARRAY_LEN(installed));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "5,2,3,1,4");

    fixture_free(&f);
}

TEST(sort_score_weighted) {
    fixture_t f;
    fixture_init(&f);
    game_t* few_votes = fixture_add_game(&f, 1, "a");
    few_votes->score = 5;
    few_votes->votes = 2;
    game_t* many_votes = fixture_add_game(&f, 2, "b");
    many_votes->score = 4.5;
    many_votes->votes = 1000;
    CHECK_FLOAT(game_score_weighted(many_votes), 4.5 * 1000 / 1100);

    const game_sort_spec_t plain[] = {{GAME_SORT_KEY_SCORE, false}};
    fixture_rebuild(&f, plain, ARRAY_LEN(plain));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "1,2");

    const game_sort_spec_t weighted[] = {{GAME_SORT_KEY_SCORE_WEIGHTED, false}};
    fixture_rebuild(&f, weighted, ARRAY_LEN(weighted));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "2,1");

    fixture_free(&f);
}

TEST(sort_playtime) {
    fixture_t f;
    fixture_init(&f);
    fixture_add_game(&f, 1, "a")->playtime = 120;
    fixture_add_game(&f, 2, "b")->playtime = 0;
    fixture_add_game(&f, 3, "c")->playtime = 7200;

    const game_sort_spec_t specs[] = {{GAME_SORT_KEY_PLAYTIME, false}};
    fixture_rebuild(&f, specs, ARRAY_LEN(specs));
    CHECK_STR(fixture_ids(&f, TAB_ID_NULL), "3,1,2");

    fixture_free(&f);
}
