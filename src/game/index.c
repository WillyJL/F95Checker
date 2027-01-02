#include "game.h"

#define PFX "Game"

#define GAME_INDEX_CMP(a, b) (((a) > (b)) - ((a) < (b)))

// Ascending goes finished an older version, finished this one, not finished
static int32_t game_index_finished_rank(const game_t* game) {
    if(m_string_empty_p(game->finished)) return 2;
    const m_string_t* current = m_string_empty_p(game->installed) ? &game->version :
                                                                    &game->installed;
    return m_string_equal_p(game->finished, *current) ? 1 : 0;
}

// Ascending goes installed an older version, installed this one, not installed
static int32_t game_index_installed_rank(const game_t* game) {
    if(m_string_empty_p(game->installed)) return 2;
    return m_string_equal_p(game->installed, game->version) ? 1 : 0;
}

static int32_t game_index_compare_key(game_sort_key_t key, const game_t* a, const game_t* b) {
    switch(key) {
    case GAME_SORT_KEY_NONE:
        return 0;
    case GAME_SORT_KEY_TYPE:
        return strcasecmp(game_type[a->type].name, game_type[b->type].name);
    case GAME_SORT_KEY_NAME:
        return m_string_cmpi(a->name, b->name);
    case GAME_SORT_KEY_DEVELOPER:
        return m_string_cmpi(a->developer, b->developer);
    case GAME_SORT_KEY_LAST_UPDATED:
        return GAME_INDEX_CMP(a->last_updated, b->last_updated);
    case GAME_SORT_KEY_LAST_LAUNCHED:
        return GAME_INDEX_CMP(a->last_launched, b->last_launched);
    case GAME_SORT_KEY_ADDED_ON:
        return GAME_INDEX_CMP(a->added_on, b->added_on);
    case GAME_SORT_KEY_FINISHED:
        return GAME_INDEX_CMP(game_index_finished_rank(a), game_index_finished_rank(b));
    case GAME_SORT_KEY_INSTALLED:
        return GAME_INDEX_CMP(game_index_installed_rank(a), game_index_installed_rank(b));
    case GAME_SORT_KEY_RATING:
        return GAME_INDEX_CMP(a->rating, b->rating);
    case GAME_SORT_KEY_NOTES:
        // Empty notes go after the rest when ascending
        if(m_string_empty_p(a->notes) != m_string_empty_p(b->notes)) {
            return m_string_empty_p(a->notes) ? 1 : -1;
        }
        return m_string_cmpi(a->notes, b->notes);
    case GAME_SORT_KEY_STATUS:
        return GAME_INDEX_CMP(a->status, b->status);
    case GAME_SORT_KEY_SCORE:
        return GAME_INDEX_CMP(a->score, b->score);
    case GAME_SORT_KEY_SCORE_WEIGHTED:
        return GAME_INDEX_CMP(game_score_weighted(a), game_score_weighted(b));
    case GAME_SORT_KEY_PLAYTIME:
        return GAME_INDEX_CMP(a->playtime, b->playtime);
    }
    return 0;
}

// qsort() has no context argument, and only the main thread rebuilds the index anyway
static thread_local const game_sort_spec_t* game_index_sort_specs;
static thread_local size_t game_index_sort_specs_count;

// One comparison over all keys, since qsort() isn't stable and can't sort one key at a time
static int32_t game_index_compare(game_t* const* a_ptr, game_t* const* b_ptr) {
    const game_t* a = *a_ptr;
    const game_t* b = *b_ptr;

    // Unchecked games first, archived games last
    const bool a_unchecked = a->type == GAME_TYPE_UNCHECKED;
    const bool b_unchecked = b->type == GAME_TYPE_UNCHECKED;
    if(a_unchecked != b_unchecked) {
        return a_unchecked ? -1 : 1;
    }
    if(a->archived != b->archived) {
        return a->archived ? 1 : -1;
    }
    // TODO: add option to pin games to top?

    for(size_t i = 0; i < game_index_sort_specs_count; i++) {
        const game_sort_spec_t* spec = &game_index_sort_specs[i];
        const int32_t res = game_index_compare_key(spec->key, a, b);
        if(res != 0) {
            return spec->ascending ? res : -res;
        }
    }

    // Ties need a fixed order, otherwise it depends on the sort algorithm
    return GAME_INDEX_CMP(a->id, b->id);
}

static void game_index_sort_array(
    game_ptr_array_ptr game_array,
    const game_sort_spec_t* sort_specs,
    size_t sort_specs_count) {
    // Empty arrays have no storage, and qsort() doesn't accept NULL
    if(game_ptr_array_empty_p(game_array)) return;

    game_index_sort_specs = sort_specs;
    game_index_sort_specs_count = sort_specs_count;
    game_ptr_array_special_sort(game_array, game_index_compare);
    game_index_sort_specs = NULL;
    game_index_sort_specs_count = 0;
}

static bool game_index_fill_array(
    game_ptr_array_ptr game_array,
    game_ptr_dict_ptr games,
    game_ptr_array_ptr manual_sort_list) {
    bool changed = false;
    if(manual_sort_list != NULL) {
        game_id_set_t listed;
        game_id_set_init(listed);
        for each(game_ptr*, game, game_ptr_array_t, manual_sort_list) {
            game_id_set_push(listed, (*game)->id);
        }
        for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, games) {
            if(!game_id_set_get(listed, pair->key)) {
                PLAT_LOG_T(PFX, "Adding game %d to manual sort list", pair->key);
                game_ptr_array_push_back(manual_sort_list, pair->value);
                changed = true;
            }
        }
        game_id_set_clear(listed);
        game_ptr_array_set(game_array, manual_sort_list);
    } else {
        game_ptr_array_reset(game_array);
        for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, games) {
            game_ptr_array_push_back(game_array, pair->value);
        }
    }
    return changed;
}

bool game_index_rebuild(
    game_index_ptr game_index,
    const game_sort_spec_t* sort_specs,
    size_t sort_specs_count,
    game_ptr_dict_ptr games,
    tab_list_ptr tabs,
    game_ptr_array_ptr manual_sort_list) {
    game_index_t new_game_index;
    game_index_init(new_game_index);

    game_ptr_array_t game_array;
    game_ptr_array_init(game_array);

    const bool manual_sort_list_changed = game_index_fill_array(
        game_array,
        games,
        manual_sort_list);
    // TODO: also do filtering

    // Split into tabs first, sorting each tab's games is faster than sorting them all together
    game_ptr_array_t empty;
    game_ptr_array_init(empty);
    game_index_set_at(new_game_index, TAB_ID_NULL, empty);
    for each(tab_t*, tab, tab_list_t, tabs) {
        game_index_set_at(new_game_index, (*tab)->id, empty);
    }
    game_ptr_array_clear(empty);

    for each(game_ptr*, game, game_ptr_array_t, game_array) {
        const tab_id_t tab_id = (*game)->tab != NULL ? (*game)->tab->id : TAB_ID_NULL;
        game_ptr_array_t* tab_game_array = game_index_get(new_game_index, tab_id);
        // Loading and deleting tabs keep games out of tabs that aren't in the list
        plat_assert(tab_game_array != NULL);
        game_ptr_array_push_back(*tab_game_array, *game);
    }

    if(manual_sort_list == NULL) {
        game_index_sort_array(
            *game_index_get(new_game_index, TAB_ID_NULL),
            sort_specs,
            sort_specs_count);
        for each(tab_t*, tab, tab_list_t, tabs) {
            game_index_sort_array(
                *game_index_get(new_game_index, (*tab)->id),
                sort_specs,
                sort_specs_count);
        }
    }

    PLAT_LOG_T(
        PFX,
        "Rebuilt index of %zu games, %s",
        game_ptr_array_size(game_array),
        manual_sort_list != NULL ? "manual sort" : "sorted");

    game_ptr_array_clear(game_array);

    game_index_move(game_index, new_game_index);
    return manual_sort_list_changed;
}
