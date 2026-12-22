#define TEST_SUITE "game_selection"
#include "test.h"

#include "game/game.h"

typedef struct {
    game_t* games[5];
    game_ptr_array_t shown;
    game_selection_t selection;
} fixture_t;

// Shown in id order 1-5
static void fixture_init(fixture_t* f) {
    game_ptr_array_init(f->shown);
    for(size_t i = 0; i < ARRAY_LEN(f->games); i++) {
        f->games[i] = game_init();
        f->games[i]->id = (game_id_t)i + 1;
        game_ptr_array_push_back(f->shown, f->games[i]);
    }
    game_selection_init(&f->selection);
}

static void fixture_free(fixture_t* f) {
    game_selection_clear(&f->selection);
    game_ptr_array_clear(f->shown);
    for(size_t i = 0; i < ARRAY_LEN(f->games); i++) {
        game_free(f->games[i]);
    }
}

// Selected ids in shown order, like "1,3"
static const char* fixture_selected(fixture_t* f) {
    static char buf[64];
    buf[0] = '\0';
    for(size_t i = 0; i < ARRAY_LEN(f->games); i++) {
        if(!game_selection_contains(&f->selection, f->games[i]->id)) continue;
        const size_t len = strlen(buf);
        snprintf(&buf[len], sizeof(buf) - len, "%s%d", len ? "," : "", f->games[i]->id);
    }
    return buf;
}

TEST(set_and_reset) {
    fixture_t f;
    fixture_init(&f);
    game_selection_set(&f.selection, 2, true);
    game_selection_set(&f.selection, 4, true);
    game_selection_set(&f.selection, 2, true);
    CHECK_INT(game_selection_count(&f.selection), 2);
    CHECK_STR(fixture_selected(&f), "2,4");
    game_selection_set(&f.selection, 2, false);
    CHECK_STR(fixture_selected(&f), "4");
    game_selection_reset(&f.selection);
    CHECK_INT(game_selection_count(&f.selection), 0);
    fixture_free(&f);
}

TEST(range) {
    fixture_t f;
    fixture_init(&f);

    // Nothing selected yet, so only that one
    game_selection_range(&f.selection, f.shown, 2);
    CHECK_STR(fixture_selected(&f), "2");

    // Backwards and forwards from the last selected one
    game_selection_set(&f.selection, 4, true);
    game_selection_range(&f.selection, f.shown, 3);
    CHECK_STR(fixture_selected(&f), "2,3,4");
    game_selection_range(&f.selection, f.shown, 5);
    CHECK_STR(fixture_selected(&f), "2,3,4,5");

    // The last one was deselected, so it doesn't start a range anymore
    game_selection_reset(&f.selection);
    game_selection_set(&f.selection, 1, true);
    game_selection_set(&f.selection, 5, true);
    game_selection_set(&f.selection, 5, false);
    game_selection_range(&f.selection, f.shown, 3);
    CHECK_STR(fixture_selected(&f), "1,3");

    fixture_free(&f);
}

TEST(prune) {
    fixture_t f;
    fixture_init(&f);
    game_selection_set(&f.selection, 1, true);
    game_selection_set(&f.selection, 3, true);
    game_selection_set(&f.selection, 99, true);
    game_ptr_array_erase(f.shown, 0);
    game_selection_prune(&f.selection, f.shown);
    CHECK_INT(game_selection_count(&f.selection), 1);
    CHECK_STR(fixture_selected(&f), "3");
    fixture_free(&f);
}

TEST(toggle_all) {
    fixture_t f;
    fixture_init(&f);
    game_selection_toggle_all(&f.selection, f.shown);
    CHECK_STR(fixture_selected(&f), "1,2,3,4,5");
    game_selection_toggle_all(&f.selection, f.shown);
    CHECK_STR(fixture_selected(&f), "");

    // Any shown one selected deselects them, hidden ones stay as they are
    game_selection_set(&f.selection, 2, true);
    game_selection_set(&f.selection, 99, true);
    game_selection_toggle_all(&f.selection, f.shown);
    CHECK_STR(fixture_selected(&f), "");
    CHECK(game_selection_contains(&f.selection, 99));
    fixture_free(&f);
}
