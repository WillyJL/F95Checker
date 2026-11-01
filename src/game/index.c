#include "game.h"

#include "gui/ui/components/_games_list.h"

// TODO: i dont like this, find ways to clean up this mess
// array of structs with function pointers would work
// but clang has no warning for incomplete array initializers
// so adding new columns would not give an error here so could forget to add here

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

static void game_index_sort_array(game_ptr_array_ptr game_array, ImGuiTableSortSpecs* sort_specs) {
    // Iterate in reverse for proper multi-sort ordering
    for(int32_t i = sort_specs->SpecsCount - 1; i >= 0; i--) {
        const ImGuiTableColumnSortSpecs* sort_spec = &sort_specs->Specs[i];
        int32_t (*sort_func)(game_t* const*, game_t* const*) = NULL;
        const bool sort_asc = sort_spec->SortDirection == ImGuiSortDirection_Ascending;

        switch((games_list_column_t)sort_spec->ColumnIndex) {
        case _GAMES_LIST_COLUMN_MAX:
        case GAMES_LIST_COLUMN_MANUAL_SORT:
        case GAMES_LIST_COLUMN_VERSION:
        case GAMES_LIST_COLUMN_FINISHED_VERSION:
        case GAMES_LIST_COLUMN_INSTALLED_VERSION:
        case GAMES_LIST_COLUMN_STATUS_AFTER_NAME:
        case GAMES_LIST_COLUMN_SEPARATOR:
        case GAMES_LIST_COLUMN_LAUNCH_BUTTON:
        case GAMES_LIST_COLUMN_OPEN_URL_BUTTON:
        case GAMES_LIST_COLUMN_COPY_URL_BUTTON:
        case GAMES_LIST_COLUMN_OPEN_FOLDER_BUTTON:
            // Not sortable
            break;
        case GAMES_LIST_COLUMN_TYPE:
            sort_func = sort_asc ? &game_index_sort_asc_type : &game_index_sort_desc_type;
            break;
        case GAMES_LIST_COLUMN_NAME:
            sort_func = sort_asc ? &game_index_sort_asc_name : &game_index_sort_desc_name;
            break;
        case GAMES_LIST_COLUMN_DEVELOPER:
            sort_func = sort_asc ? &game_index_sort_asc_developer :
                                   &game_index_sort_desc_developer;
            break;
        case GAMES_LIST_COLUMN_LAST_UPDATED:
            sort_func = sort_asc ? &game_index_sort_asc_last_updated :
                                   &game_index_sort_desc_last_updated;
            break;
        case GAMES_LIST_COLUMN_LAST_LAUNCHED:
            sort_func = sort_asc ? &game_index_sort_asc_last_launched :
                                   &game_index_sort_desc_last_launched;
            break;
        case GAMES_LIST_COLUMN_ADDED_ON:
            sort_func = sort_asc ? &game_index_sort_asc_added_on : &game_index_sort_desc_added_on;
            break;
        case GAMES_LIST_COLUMN_FINISHED_CHECKBOX:
            sort_func = sort_asc ? &game_index_sort_asc_finished : &game_index_sort_desc_finished;
            break;
        case GAMES_LIST_COLUMN_INSTALLED_CHECKBOX:
            sort_func = sort_asc ? &game_index_sort_asc_installed :
                                   &game_index_sort_desc_installed;
            break;
        case GAMES_LIST_COLUMN_RATING:
            sort_func = sort_asc ? &game_index_sort_asc_rating : &game_index_sort_desc_rating;
            break;
        case GAMES_LIST_COLUMN_NOTES:
            sort_func = sort_asc ? &game_index_sort_asc_notes : &game_index_sort_desc_notes;
            break;
        case GAMES_LIST_COLUMN_STATUS_OWN_COLUMN:
            sort_func = sort_asc ? &game_index_sort_asc_status : &game_index_sort_desc_status;
            break;
        case GAMES_LIST_COLUMN_SCORE:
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
    ImGuiTableSortSpecs* sort_specs,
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
        game_index_sort_array(game_array, sort_specs);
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

    game_ptr_array_clear(game_array);

    game_index_move(game_index, new_game_index);
    return manual_sort_list_changed;
}
