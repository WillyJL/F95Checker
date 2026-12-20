#include "game.h"

#define PFX "Game"

static int32_t game_index_sort_asc_type(game_t* const* a, game_t* const* b) {
    return strcasecmp(game_type[(*a)->type].name, game_type[(*b)->type].name);
}
static int32_t game_index_sort_desc_type(game_t* const* a, game_t* const* b) {
    return -strcasecmp(game_type[(*a)->type].name, game_type[(*b)->type].name);
}

static int32_t game_index_sort_asc_name(game_t* const* a, game_t* const* b) {
    return m_string_cmpi((*a)->name, (*b)->name);
}
static int32_t game_index_sort_desc_name(game_t* const* a, game_t* const* b) {
    return -m_string_cmpi((*a)->name, (*b)->name);
}

static int32_t game_index_sort_asc_developer(game_t* const* a, game_t* const* b) {
    return m_string_cmpi((*a)->developer, (*b)->developer);
}
static int32_t game_index_sort_desc_developer(game_t* const* a, game_t* const* b) {
    return -m_string_cmpi((*a)->developer, (*b)->developer);
}

static int32_t game_index_sort_asc_last_updated(game_t* const* a, game_t* const* b) {
    return ((*a)->last_updated < (*b)->last_updated) ? -1 :
                                                       ((*a)->last_updated > (*b)->last_updated);
}
static int32_t game_index_sort_desc_last_updated(game_t* const* a, game_t* const* b) {
    return ((*a)->last_updated > (*b)->last_updated) ? -1 :
                                                       ((*a)->last_updated < (*b)->last_updated);
}

static int32_t game_index_sort_asc_last_launched(game_t* const* a, game_t* const* b) {
    return ((*a)->last_launched < (*b)->last_launched) ?
               -1 :
               ((*a)->last_launched > (*b)->last_launched);
}
static int32_t game_index_sort_desc_last_launched(game_t* const* a, game_t* const* b) {
    return ((*a)->last_launched > (*b)->last_launched) ?
               -1 :
               ((*a)->last_launched < (*b)->last_launched);
}

static int32_t game_index_sort_asc_added_on(game_t* const* a, game_t* const* b) {
    return ((*a)->added_on < (*b)->added_on) ? -1 : ((*a)->added_on > (*b)->added_on);
}
static int32_t game_index_sort_desc_added_on(game_t* const* a, game_t* const* b) {
    return ((*a)->added_on > (*b)->added_on) ? -1 : ((*a)->added_on < (*b)->added_on);
}

static int32_t game_index_sort_asc_finished(game_t* const* a, game_t* const* b) {
    // FIXME: placeholder, sort correctly
    return ((*a)->id < (*b)->id) ? -1 : ((*a)->id > (*b)->id);
}
static int32_t game_index_sort_desc_finished(game_t* const* a, game_t* const* b) {
    // FIXME: placeholder, sort correctly
    return ((*a)->id < (*b)->id) ? -1 : ((*a)->id > (*b)->id);
}

static int32_t game_index_sort_asc_installed(game_t* const* a, game_t* const* b) {
    // FIXME: placeholder, sort correctly
    return ((*a)->id < (*b)->id) ? -1 : ((*a)->id > (*b)->id);
}
static int32_t game_index_sort_desc_installed(game_t* const* a, game_t* const* b) {
    // FIXME: placeholder, sort correctly
    return ((*a)->id < (*b)->id) ? -1 : ((*a)->id > (*b)->id);
}

static int32_t game_index_sort_asc_rating(game_t* const* a, game_t* const* b) {
    return ((*a)->rating < (*b)->rating) ? -1 : ((*a)->rating > (*b)->rating);
}
static int32_t game_index_sort_desc_rating(game_t* const* a, game_t* const* b) {
    return ((*a)->rating > (*b)->rating) ? -1 : ((*a)->rating < (*b)->rating);
}

static int32_t game_index_sort_asc_notes(game_t* const* a, game_t* const* b) {
    return (m_string_empty_p((*a)->notes) || m_string_empty_p((*b)->notes)) ?
               (m_string_empty_p((*a)->notes) > m_string_empty_p((*b)->notes)) :
               m_string_cmpi((*a)->notes, (*b)->notes);
}
static int32_t game_index_sort_desc_notes(game_t* const* a, game_t* const* b) {
    return (m_string_empty_p((*a)->notes) || m_string_empty_p((*b)->notes)) ?
               (m_string_empty_p((*a)->notes) < m_string_empty_p((*b)->notes)) :
               -m_string_cmpi((*a)->notes, (*b)->notes);
}

static int32_t game_index_sort_asc_status(game_t* const* a, game_t* const* b) {
    return ((*a)->status < (*b)->status) ? -1 : ((*a)->status > (*b)->status);
}
static int32_t game_index_sort_desc_status(game_t* const* a, game_t* const* b) {
    return ((*a)->status > (*b)->status) ? -1 : ((*a)->status < (*b)->status);
}

static int32_t game_index_sort_asc_score(game_t* const* a, game_t* const* b) {
    return ((*a)->score < (*b)->score) ? -1 : ((*a)->score > (*b)->score);
}
static int32_t game_index_sort_desc_score(game_t* const* a, game_t* const* b) {
    return ((*a)->score > (*b)->score) ? -1 : ((*a)->score < (*b)->score);
}

static int32_t game_index_sort_archived(game_t* const* a, game_t* const* b) {
    return (*a)->archived > (*b)->archived;
}

static int32_t game_index_sort_unchecked(game_t* const* a, game_t* const* b) {
    return ((*a)->type == GAME_TYPE_UNCHECKED) < ((*b)->type == GAME_TYPE_UNCHECKED);
}

static void game_index_sort_array(
    game_ptr_array_ptr game_array,
    const game_sort_spec_t* sort_specs,
    size_t sort_specs_count) {
    // Iterate in reverse for proper multi-sort ordering
    for(size_t i = sort_specs_count; i-- > 0;) {
        int32_t (*sort_func)(game_t* const*, game_t* const*) = NULL;
        const bool sort_asc = sort_specs[i].ascending;

        switch(sort_specs[i].key) {
        case GAME_SORT_KEY_NONE:
            break;
        case GAME_SORT_KEY_TYPE:
            sort_func = sort_asc ? &game_index_sort_asc_type : &game_index_sort_desc_type;
            break;
        case GAME_SORT_KEY_NAME:
            sort_func = sort_asc ? &game_index_sort_asc_name : &game_index_sort_desc_name;
            break;
        case GAME_SORT_KEY_DEVELOPER:
            sort_func = sort_asc ? &game_index_sort_asc_developer :
                                   &game_index_sort_desc_developer;
            break;
        case GAME_SORT_KEY_LAST_UPDATED:
            sort_func = sort_asc ? &game_index_sort_asc_last_updated :
                                   &game_index_sort_desc_last_updated;
            break;
        case GAME_SORT_KEY_LAST_LAUNCHED:
            sort_func = sort_asc ? &game_index_sort_asc_last_launched :
                                   &game_index_sort_desc_last_launched;
            break;
        case GAME_SORT_KEY_ADDED_ON:
            sort_func = sort_asc ? &game_index_sort_asc_added_on : &game_index_sort_desc_added_on;
            break;
        case GAME_SORT_KEY_FINISHED:
            sort_func = sort_asc ? &game_index_sort_asc_finished : &game_index_sort_desc_finished;
            break;
        case GAME_SORT_KEY_INSTALLED:
            sort_func = sort_asc ? &game_index_sort_asc_installed :
                                   &game_index_sort_desc_installed;
            break;
        case GAME_SORT_KEY_RATING:
            sort_func = sort_asc ? &game_index_sort_asc_rating : &game_index_sort_desc_rating;
            break;
        case GAME_SORT_KEY_NOTES:
            sort_func = sort_asc ? &game_index_sort_asc_notes : &game_index_sort_desc_notes;
            break;
        case GAME_SORT_KEY_STATUS:
            sort_func = sort_asc ? &game_index_sort_asc_status : &game_index_sort_desc_status;
            break;
        case GAME_SORT_KEY_SCORE:
            // FIXME: use weighted score if set
            sort_func = sort_asc ? &game_index_sort_asc_score : &game_index_sort_desc_score;
            break;
        }
        if(sort_func != NULL) {
            game_ptr_array_special_sort(game_array, sort_func);
        }
    }

    // Group into archived and unchecked
    game_ptr_array_special_sort(game_array, game_index_sort_archived);
    game_ptr_array_special_sort(game_array, game_index_sort_unchecked);
    // TODO: add option to pin games to top?
}

static bool game_index_fill_array(
    game_ptr_array_ptr game_array,
    game_ptr_dict_ptr games,
    game_ptr_array_ptr manual_sort_list) {
    bool changed = false;
    if(manual_sort_list != NULL) {
        for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, games) {
            bool found = false;
            for each(game_ptr*, game, game_ptr_array_t, manual_sort_list) {
                if(*game == pair->value) {
                    found = true;
                    break;
                }
            }
            if(!found) {
                PLAT_LOG_T(PFX, "Adding game %d to manual sort list", pair->key);
                game_ptr_array_push_back(manual_sort_list, pair->value);
                changed = true;
            }
        }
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
    if(manual_sort_list == NULL) {
        game_index_sort_array(game_array, sort_specs, sort_specs_count);
    }
    // FIXME: check if sorting each bucket after splitting based on tabs is faster

    game_ptr_array_t tab_game_array;
    game_ptr_array_init(tab_game_array);

    for each(game_ptr*, game, game_ptr_array_t, game_array) {
        if((*game)->tab == NULL) {
            game_ptr_array_push_back(tab_game_array, *game);
        }
    }
    game_index_set_at(new_game_index, TAB_ID_NULL, tab_game_array);

    for each(tab_t*, tab, tab_list_t, tabs) {
        game_ptr_array_reset(tab_game_array);
        for each(game_ptr*, game, game_ptr_array_t, game_array) {
            if((*game)->tab == *tab) {
                game_ptr_array_push_back(tab_game_array, *game);
            }
        }
        game_index_set_at(new_game_index, (*tab)->id, tab_game_array);
    }

    game_ptr_array_clear(tab_game_array);

    PLAT_LOG_T(
        PFX,
        "Rebuilt index of %zu games, %s",
        game_ptr_array_size(game_array),
        manual_sort_list != NULL ? "manual sort" : "sorted");

    game_ptr_array_clear(game_array);

    game_index_move(game_index, new_game_index);
    return manual_sort_list_changed;
}
