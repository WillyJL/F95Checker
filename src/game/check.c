#include "check.h"

#include <errno.h>

bool game_last_check_before(const char* before, const char* checked) {
    if(checked == NULL || checked[0] == '\0') {
        checked = "0";
    }
    // Missing fields are 0, the first one that differs decides
    while(*before != '\0' || *checked != '\0') {
        char* end;
        const long long checked_field = strtoll(checked, &end, 10);
        checked = end;
        const long long before_field = strtoll(before, &end, 10);
        before = end;
        if(checked_field != before_field) return checked_field < before_field;
        if(*checked == '.') checked++;
        if(*before == '.') before++;
        // Python would fail on fields that aren't numbers, here they stop the comparison
        if((*checked != '\0' && !isdigit((uint8_t)*checked)) ||
           (*before != '\0' && !isdigit((uint8_t)*before))) {
            break;
        }
    }
    return false;
}

bool game_refresh_skips(
    const game_t* game,
    bool refresh_archived,
    bool refresh_completed,
    bool image_missing) {
    if(game->custom) return true;
    if(game->archived && !refresh_archived) return true;
    // Completed games still refresh to get their image back
    if(!image_missing && game->status == GAME_STATUS_COMPLETED && !refresh_completed) return true;
    return false;
}

bool game_needs_full_check(
    const game_t* game,
    timestamp_t last_changed,
    bool full,
    const char* app_version,
    bool image_missing) {
    if(full) return true;
    // A new version might know about them now
    if(!m_string_equal_cstr_p(game->last_check_version, app_version) &&
       (m_bitset_get(game->tags, GAME_TAG_UNKNOWN) || game->type == GAME_TYPE_UNKNOWN ||
        game->status == GAME_STATUS_UNKNOWN)) {
        return true;
    }
    if(game->status == GAME_STATUS_UNCHECKED) return true;
    if(last_changed > game->last_full_check) return true;
    if(image_missing &&
       (m_string_start_with_str_p(game->image_url, "http") || m_string_empty_p(game->image_url))) {
        return true;
    }
    // Switch away from HEAD requests, new version parsing
    return game_last_check_before("10.1.1", m_string_get_cstr(game->last_check_version));
}

void game_check_result_init(game_check_result_t* result) {
    result->updated = false;
    m_string_init(result->old_name);
    m_string_init(result->old_version);
    result->old_status = GAME_STATUS_UNCHECKED;
    result->fetch_image = false;
    game_timeline_event_list_init(result->events);
}

void game_check_result_clear(game_check_result_t* result) {
    m_string_clear(result->old_name);
    m_string_clear(result->old_version);
    game_timeline_event_list_clear(result->events);
}

void game_check_float_format(float32_t value, m_string_ptr out) {
    char buf[32];
    for(int32_t precision = 1; precision <= 9; precision++) {
        snprintf(buf, sizeof(buf), "%.*g", precision, (float64_t)value);
        if(strtof(buf, NULL) == value) break;
    }
    m_string_set_cstr(out, buf);
    if(strpbrk(buf, ".einf") == NULL) {
        m_string_cat_cstr(out, ".0");
    }
}

static m_string_list_ptr game_check_event(
    game_check_result_t* result,
    game_timeline_event_type_t type) {
    game_timeline_event_t* event = game_timeline_event_list_push_back_new(result->events);
    (*event)->type = type;
    (*event)->timestamp = 0;
    return (*event)->arguments;
}

static void game_check_event_args(
    game_check_result_t* result,
    game_timeline_event_type_t type,
    const char* first,
    const char* second) {
    m_string_list_ptr args = game_check_event(result, type);
    m_string_set_cstr(*m_string_list_push_back_new(args), first);
    if(second != NULL) {
        m_string_set_cstr(*m_string_list_push_back_new(args), second);
    }
}

// Tags in one and not the other, by id where Python keeps the order the API gives them in
static void game_check_tags_diff(m_bitset_srcptr from, m_bitset_srcptr without, m_string_ptr out) {
    m_string_reset(out);
    for(size_t tag = 0; tag < _GAME_TAG_MAX; tag++) {
        if(!m_bitset_get(from, tag) || m_bitset_get(without, tag)) continue;
        if(!m_string_empty_p(out)) {
            m_string_cat_cstr(out, ", ");
        }
        m_string_cat_cstr(out, game_tag[tag].name);
    }
}

static void game_check_score_event(
    game_check_result_t* result,
    const game_t* game,
    const f95indexer_thread_t* thread) {
    m_string_list_ptr args = game_check_event(
        result,
        game->score < thread->score ? GAME_TIMELINE_EVENT_SCORE_INCREASED :
                                      GAME_TIMELINE_EVENT_SCORE_DECREASED);
    game_check_float_format(game->score, *m_string_list_push_back_new(args));
    m_string_printf(*m_string_list_push_back_new(args), "%u", game->votes);
    game_check_float_format(thread->score, *m_string_list_push_back_new(args));
    m_string_printf(*m_string_list_push_back_new(args), "%u", thread->votes);
}

static bool game_check_string_lists_equal(m_string_list_srcptr a, m_string_list_srcptr b) {
    if(m_string_list_size(a) != m_string_list_size(b)) return false;
    m_string_list_it_t it_a;
    m_string_list_it_t it_b;
    for(m_string_list_it(it_a, a), m_string_list_it(it_b, b); !m_string_list_end_p(it_a);
        m_string_list_next(it_a), m_string_list_next(it_b)) {
        if(!m_string_equal_p(*m_string_list_cref(it_a), *m_string_list_cref(it_b))) return false;
    }
    return true;
}

void game_apply_thread(
    game_t* game,
    const f95indexer_thread_t* thread,
    timestamp_t last_changed,
    const char* app_version,
    bool image_missing,
    game_check_result_t* result) {
    plat_assert(thread->has_data);
    const char* checked = m_string_get_cstr(game->last_check_version);
    const game_status_t old_status = game->status;
    const bool was_unchecked = old_status == GAME_STATUS_UNCHECKED;
    m_string_set(result->old_name, game->name);
    m_string_set(result->old_version, game->version);
    result->old_status = old_status;

    m_string_t version;
    m_string_init_set(version, thread->version);
    if(m_string_empty_p(version)) {
        m_string_set_cstr(version, "N/A");
    }

    if(!was_unchecked) {
        if(!m_string_equal_p(game->developer, thread->developer)) {
            game_check_event_args(
                result,
                GAME_TIMELINE_EVENT_CHANGED_DEVELOPER,
                m_string_get_cstr(game->developer),
                m_string_get_cstr(thread->developer));
        }
        if(game->type != thread->type) {
            game_check_event_args(
                result,
                GAME_TIMELINE_EVENT_CHANGED_TYPE,
                game_type[game->type].name,
                game_type[thread->type].name);
        }
        m_string_t tags;
        m_string_init(tags);
        game_check_tags_diff(thread->tags, game->tags, tags);
        if(!m_string_empty_p(tags)) {
            game_check_event_args(
                result,
                GAME_TIMELINE_EVENT_TAGS_ADDED,
                m_string_get_cstr(tags),
                NULL);
        }
        game_check_tags_diff(game->tags, thread->tags, tags);
        if(!m_string_empty_p(tags)) {
            game_check_event_args(
                result,
                GAME_TIMELINE_EVENT_TAGS_REMOVED,
                m_string_get_cstr(tags),
                NULL);
        }
        m_string_clear(tags);
        if(game->score != thread->score) {
            game_check_score_event(result, game, thread);
        }
    }

    // Parsing changes in older versions shouldn't look like updates
    const bool breaking_name_parsing = game_last_check_before("9.6.4", checked);
    const bool breaking_version_parsing = game_last_check_before("10.1.1", checked);
    const bool breaking_keep_old_image = game_last_check_before("9.0", checked);

    // Keeps finished and installed marked through version parsing changes
    if(breaking_version_parsing || was_unchecked) {
        if(m_string_equal_p(result->old_version, game->finished)) {
            m_string_set(game->finished, version);
        }
        if(m_string_equal_p(result->old_version, game->installed)) {
            m_string_set(game->installed, version);
        }
        m_string_set(result->old_version, version);
    } else if(!m_string_equal_p(version, result->old_version) && !game->archived) {
        game->updated = true;
    }
    if(breaking_name_parsing) {
        m_string_set(result->old_name, thread->name);
    }

    result->fetch_image = image_missing;
    if(!m_string_equal_cstr_p(game->image_url, "custom") && !breaking_keep_old_image) {
        result->fetch_image = result->fetch_image ||
                              !m_string_equal_p(thread->image_url, game->image_url);
    }

    if(!m_string_list_empty_p(thread->unknown_tags) &&
       !game_check_string_lists_equal(game->unknown_tags, thread->unknown_tags)) {
        game->unknown_tags_flag = true;
    }

    m_string_set(game->name, thread->name);
    m_string_set(game->version, version);
    m_string_set(game->developer, thread->developer);
    game->type = thread->type;
    game->status = thread->status;
    m_string_printf(game->url, "%s%d", GAME_THREAD_URL, game->id);
    game->last_updated = thread->last_updated;
    // Retried on the next refresh while the API has an error, so its warning shows again
    if(m_string_empty_p(thread->index_error)) {
        game->last_full_check = last_changed;
    }
    m_string_set_cstr(game->last_check_version, app_version);
    game->score = thread->score;
    game->votes = thread->votes;
    m_string_set(game->description, thread->description);
    m_string_set(game->changelog, thread->changelog);
    m_bitset_set(game->tags, thread->tags);
    m_string_list_set(game->unknown_tags, thread->unknown_tags);
    // TODO: download the image first, it can end up at another url
    if(result->fetch_image) {
        m_string_set(game->image_url, thread->image_url);
    }
    m_string_list_set(game->previews_urls, thread->previews_urls);
    game_download_list_set(game->downloads, thread->downloads);
    game->reviews_total = thread->reviews_total;
    game_review_list_set(game->reviews, thread->reviews);

    const bool changed_name = !m_string_equal_p(thread->name, result->old_name);
    const bool changed_status = thread->status != old_status;
    const bool changed_version = !m_string_equal_p(version, result->old_version);
    if(!was_unchecked) {
        if(changed_name) {
            game_check_event_args(
                result,
                GAME_TIMELINE_EVENT_CHANGED_NAME,
                m_string_get_cstr(result->old_name),
                m_string_get_cstr(game->name));
        }
        if(changed_status) {
            game_check_event_args(
                result,
                GAME_TIMELINE_EVENT_CHANGED_STATUS,
                game_status[old_status].name,
                game_status[game->status].name);
        }
        if(changed_version) {
            game_check_event_args(
                result,
                GAME_TIMELINE_EVENT_CHANGED_VERSION,
                m_string_get_cstr(result->old_version),
                m_string_get_cstr(game->version));
        }
    }
    result->updated = !game->archived && !was_unchecked &&
                      (changed_name || changed_status || changed_version);
    m_string_clear(version);
}
