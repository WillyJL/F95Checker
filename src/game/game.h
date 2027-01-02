#pragma once

#include <plat/plat.h>

#include "types.h"

#include "types/datetime.h"
#include "types/label.h"
#include "types/tab.h"

#define GAME_IMAGE_URL_MISSING ("missing")
#define GAME_THREAD_URL        ("https://f95zone.to/threads/")

typedef int32_t game_id_t;
#define M_OPL_game_id_t() M_INT_OPLIST(int32_t)

M_ARRAY_DEF(game_id_array, game_id_t)
#define M_OPL_game_id_array_t() M_ARRAY_OPLIST(game_id_array, M_OPL_game_id_t())

typedef struct {
    game_id_t id;
    bool custom;
    m_string_t name;
    m_string_t version;
    m_string_t developer;
    game_type_t type;
    game_status_t status;
    m_string_t url;
    datestamp_t added_on;
    datestamp_t last_updated;
    timestamp_t last_full_check;
    m_string_t last_check_version;
    datestamp_t last_launched;
    float64_t playtime;
    float32_t score;
    uint32_t votes;
    float32_t rating;
    m_string_t finished;
    m_string_t installed;
    bool updated;
    bool archived;
    m_string_list_t executables;
    m_string_t launch_wrapper[_PLAT_OS_MAX];
    m_string_t description;
    m_string_t changelog;
    m_bitset_t tags;
    m_string_list_t unknown_tags;
    bool unknown_tags_flag;
    label_ptr_list_t labels;
    tab_ptr tab;
    m_string_t notes;
    m_string_t image_url;
    m_string_list_t previews_urls;
    game_download_list_t downloads;
    uint32_t reviews_total;
    game_review_list_t reviews;
    game_timeline_event_list_t timeline_events;

    // Not saved, from the last game_exe_validate()
    m_bitset_t executables_valids;
    bool executables_valid;
} game_t;
typedef game_t* game_ptr;
#define M_OPL_game_ptr() M_OPEXTEND(M_PTR_OPLIST, CMP(M_CMP_DEFAULT))

game_t* game_init();
void game_free(game_t* game);

// Score pulled towards 0 when there are few votes
float64_t game_score_weighted(const game_t* game);

// Finished the installed version, or the latest if none is installed
bool game_installed_finished(const game_t* game);
// Finishing marks the installed version, or the latest if none is installed. True if it changed.
bool game_set_finished(game_t* game, bool finished);
// Installing marks the latest version and clears the updated flag. True if it changed.
bool game_set_installed(game_t* game, bool installed);

// For the clipboard, BBCode links show the name
void game_url_format(const game_t* game, bool bbcode, m_string_ptr out);
// Playtime in seconds as shown in the ui, empty if never played
void game_playtime_format(float64_t playtime, char* buf, size_t size);

M_DICT_OA_DEF2(game_ptr_dict, game_id_t, game_ptr)
#define M_OPL_game_ptr_dict_t() M_DICT_OPLIST(game_ptr_dict, M_OPL_game_id_t(), M_OPL_game_ptr())

// The sort M*LIB adds with CMP swaps elements with memcpy() of sizeof(element), here the pointer
M_ARRAY_DEF(game_ptr_array, game_ptr, M_OPL_game_ptr()) // NOLINT(bugprone-sizeof-expression)
#define M_OPL_game_ptr_array_t() M_ARRAY_OPLIST(game_ptr_array, M_OPL_game_ptr())

M_DICT_OA_DEF2(game_index, tab_id_t, game_ptr_array_t)
#define M_OPL_game_index_t() M_DICT_OPLIST(game_index, M_OPL_tab_id_t(), M_OPL_game_ptr_array_t())

typedef enum : uint8_t {
    GAME_SORT_KEY_NONE = 0,
    GAME_SORT_KEY_TYPE,
    GAME_SORT_KEY_NAME,
    GAME_SORT_KEY_DEVELOPER,
    GAME_SORT_KEY_LAST_UPDATED,
    GAME_SORT_KEY_LAST_LAUNCHED,
    GAME_SORT_KEY_ADDED_ON,
    GAME_SORT_KEY_FINISHED,
    GAME_SORT_KEY_INSTALLED,
    GAME_SORT_KEY_RATING,
    GAME_SORT_KEY_NOTES,
    GAME_SORT_KEY_STATUS,
    GAME_SORT_KEY_SCORE,
    GAME_SORT_KEY_SCORE_WEIGHTED,
    GAME_SORT_KEY_PLAYTIME,
} game_sort_key_t;

typedef struct {
    game_sort_key_t key;
    bool ascending;
} game_sort_spec_t;

// Sort specs are in priority order, pass manual_sort_list to use manual sorting instead,
// missing games are appended to it and true is returned
bool game_index_rebuild(
    game_index_ptr game_index,
    const game_sort_spec_t* sort_specs,
    size_t sort_specs_count,
    game_ptr_dict_ptr games,
    tab_list_ptr tabs,
    game_ptr_array_ptr manual_sort_list);

M_DICT_SET_DEF(game_id_set, game_id_t, M_OPL_game_id_t())
#define M_OPL_game_id_set_t() M_DICT_SET_OPLIST(game_id_set, M_OPL_game_id_t())

// Ids, so removed games don't leave dangling pointers behind
typedef struct {
    game_id_set_t ids;
    // Where shift click ranges start, only used while it's still selected
    game_id_t last;
} game_selection_t;

void game_selection_init(game_selection_t* selection);
void game_selection_clear(game_selection_t* selection);
bool game_selection_contains(const game_selection_t* selection, game_id_t id);
size_t game_selection_count(const game_selection_t* selection);
void game_selection_set(game_selection_t* selection, game_id_t id, bool selected);
void game_selection_reset(game_selection_t* selection);
// Selects the shown games from the last selected one to this one, or only this one without it
void game_selection_range(game_selection_t* selection, game_ptr_array_ptr shown, game_id_t id);
// Selects all shown games, or deselects them if any of them is selected
void game_selection_toggle_all(game_selection_t* selection, game_ptr_array_ptr shown);
// Deselects games that aren't shown anymore
void game_selection_prune(game_selection_t* selection, game_ptr_array_ptr shown);

// Unknown tags of all games, each once, one per line
void game_unknown_tags_join(game_ptr_dict_ptr games, m_string_ptr out);
