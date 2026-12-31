#include "game.h"

game_t* game_init() {
    game_t* game = calloc(1, sizeof(game_t));

    m_string_init(game->name);
    m_string_init(game->version);
    m_string_init(game->developer);
    m_string_init(game->url);
    m_string_init(game->last_check_version);
    m_string_init(game->finished);
    m_string_init(game->installed);

    m_string_list_init(game->executables);
    m_bitset_init(game->executables_valids);
    game->executables_valid = true;
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        m_string_init(game->launch_wrapper[os]);
    }

    m_string_init(game->description);
    m_string_init(game->changelog);

    m_bitset_init(game->tags);
    m_bitset_resize(game->tags, _GAME_TAG_MAX);

    m_string_list_init(game->unknown_tags);

    label_ptr_list_init(game->labels);

    m_string_init(game->notes);
    m_string_init(game->image_url);

    m_string_list_init(game->previews_urls);

    game_download_list_init(game->downloads);

    game_review_list_init(game->reviews);

    game_timeline_event_list_init(game->timeline_events);

    return game;
}

float64_t game_score_weighted(const game_t* game) {
    // Bayesian average with 100 votes of 0 stars as the prior
    const float64_t prior_votes = 100;
    const float64_t prior_score = 0;
    return (game->votes * (float64_t)game->score + prior_votes * prior_score) /
           (game->votes + prior_votes);
}

bool game_installed_finished(const game_t* game) {
    const m_string_t* current = m_string_empty_p(game->installed) ? &game->version :
                                                                    &game->installed;
    return m_string_equal_p(game->finished, *current);
}

bool game_set_finished(game_t* game, bool finished) {
    if(finished) {
        if(game_installed_finished(game)) return false;
        // Also replaces an older finished version
        m_string_set(
            game->finished,
            m_string_empty_p(game->installed) ? game->version : game->installed);
        return true;
    }
    if(m_string_empty_p(game->finished)) return false;
    m_string_reset(game->finished);
    return true;
}

bool game_set_installed(game_t* game, bool installed) {
    if(installed) {
        if(m_string_equal_p(game->installed, game->version)) return false;
        m_string_set(game->installed, game->version);
        game->updated = false;
        return true;
    }
    if(m_string_empty_p(game->installed)) return false;
    m_string_reset(game->installed);
    return true;
}

void game_url_format(const game_t* game, bool bbcode, m_string_ptr out) {
    if(bbcode) {
        m_string_printf(
            out,
            "[URL='%s']%s[/URL]",
            m_string_get_cstr(game->url),
            m_string_get_cstr(game->name));
    } else {
        m_string_set(out, game->url);
    }
}

void game_playtime_format(float64_t playtime, char* buf, size_t size) {
    if(playtime >= 3600) {
        snprintf(buf, size, "%.1fh", playtime / 3600);
    } else if(playtime >= 60) {
        snprintf(buf, size, "%dm", (int32_t)(playtime / 60));
    } else if(playtime > 0) {
        snprintf(buf, size, "<1m");
    } else {
        snprintf(buf, size, "%s", "");
    }
}

void game_free(game_t* game) {
    m_string_clear(game->name);
    m_string_clear(game->version);
    m_string_clear(game->developer);
    m_string_clear(game->url);
    m_string_clear(game->last_check_version);
    m_string_clear(game->finished);
    m_string_clear(game->installed);

    m_string_list_clear(game->executables);
    m_bitset_clear(game->executables_valids);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        m_string_clear(game->launch_wrapper[os]);
    }

    m_string_clear(game->description);
    m_string_clear(game->changelog);

    m_bitset_clear(game->tags);

    m_string_list_clear(game->unknown_tags);

    label_ptr_list_clear(game->labels);

    m_string_clear(game->notes);
    m_string_clear(game->image_url);

    m_string_list_clear(game->previews_urls);

    game_download_list_clear(game->downloads);

    game_review_list_clear(game->reviews);

    game_timeline_event_list_clear(game->timeline_events);

    free(game);
}

void game_unknown_tags_join(game_ptr_dict_ptr games, m_string_ptr out) {
    m_string_reset(out);
    m_string_list_t seen;
    m_string_list_init(seen);
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, games) {
        for each(m_string_t*, tag, m_string_list_t, pair->value->unknown_tags) {
            bool dupe = false;
            for each(m_string_t*, other, m_string_list_t, seen) {
                dupe = dupe || m_string_equal_p(*tag, *other);
            }
            if(dupe) continue;
            m_string_list_push_back(seen, *tag);
            if(!m_string_empty_p(out)) {
                m_string_push_back(out, '\n');
            }
            m_string_cat(out, *tag);
        }
    }
    m_string_list_clear(seen);
}
