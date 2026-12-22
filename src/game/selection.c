#include "game.h"

void game_selection_init(game_selection_t* selection) {
    game_id_set_init(selection->ids);
    selection->last = 0;
}

void game_selection_clear(game_selection_t* selection) {
    game_id_set_clear(selection->ids);
}

bool game_selection_contains(const game_selection_t* selection, game_id_t id) {
    return game_id_set_get(selection->ids, id) != NULL;
}

size_t game_selection_count(const game_selection_t* selection) {
    return game_id_set_size(selection->ids);
}

void game_selection_set(game_selection_t* selection, game_id_t id, bool selected) {
    if(selected) {
        game_id_set_push(selection->ids, id);
        selection->last = id;
    } else {
        game_id_set_erase(selection->ids, id);
    }
}

void game_selection_reset(game_selection_t* selection) {
    game_id_set_reset(selection->ids);
}

static size_t game_selection_find(game_ptr_array_ptr shown, game_id_t id) {
    for(size_t i = 0; i < game_ptr_array_size(shown); i++) {
        if((*game_ptr_array_get(shown, i))->id == id) return i;
    }
    return SIZE_MAX;
}

void game_selection_range(game_selection_t* selection, game_ptr_array_ptr shown, game_id_t id) {
    size_t start = SIZE_MAX;
    if(game_selection_contains(selection, selection->last)) {
        start = game_selection_find(shown, selection->last);
    }
    size_t end = game_selection_find(shown, id);
    if(start == SIZE_MAX || end == SIZE_MAX) {
        game_selection_set(selection, id, true);
        return;
    }

    if(start > end) {
        M_SWAP(size_t, start, end);
    }
    for(size_t i = start; i <= end; i++) {
        game_id_set_push(selection->ids, (*game_ptr_array_get(shown, i))->id);
    }
    selection->last = id;
}

void game_selection_prune(game_selection_t* selection, game_ptr_array_ptr shown) {
    game_id_set_t kept;
    game_id_set_init(kept);
    for each(game_ptr*, game, game_ptr_array_t, shown) {
        if(game_selection_contains(selection, (*game)->id)) {
            game_id_set_push(kept, (*game)->id);
        }
    }
    game_id_set_move(selection->ids, kept);
}

void game_selection_toggle_all(game_selection_t* selection, game_ptr_array_ptr shown) {
    bool any = false;
    for each(game_ptr*, game, game_ptr_array_t, shown) {
        any = any || game_selection_contains(selection, (*game)->id);
    }
    for each(game_ptr*, game, game_ptr_array_t, shown) {
        game_selection_set(selection, (*game)->id, !any);
    }
}
