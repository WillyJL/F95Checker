#define TEST_SUITE "game"
#include "test.h"

#include "game/check.h"
#include "game/game.h"

TEST(set_finished) {
    game_t* game = game_init();
    m_string_set(game->version, "1.0");

    // Not installed finishes the latest, only once
    const bool finished = game_set_finished(game, true);
    const bool finished_again = game_set_finished(game, true);
    const bool latest = game_installed_finished(game);
    const bool unfinished = game_set_finished(game, false);
    const bool unfinished_again = game_set_finished(game, false);

    // Installed older version finishes that one, replacing an even older finished one
    m_string_set(game->installed, "0.9");
    m_string_set(game->finished, "0.8");
    const bool outdated = !game_installed_finished(game);
    const bool replaced = game_set_finished(game, true);
    m_string_t replaced_version;
    m_string_init_set(replaced_version, game->finished);
    game_free(game);

    CHECK(finished);
    CHECK(!finished_again);
    CHECK(latest);
    CHECK(unfinished);
    CHECK(!unfinished_again);
    CHECK(outdated);
    CHECK(replaced);
    CHECK_MSTR(replaced_version, "0.9");
    m_string_clear(replaced_version);
}

TEST(set_installed) {
    game_t* game = game_init();
    m_string_set(game->version, "1.0");
    game->updated = true;

    const bool installed = game_set_installed(game, true);
    m_string_t installed_version;
    m_string_init_set(installed_version, game->installed);
    const bool updated_cleared = !game->updated;
    const bool installed_again = game_set_installed(game, true);
    const bool uninstalled = game_set_installed(game, false);
    const bool uninstalled_again = game_set_installed(game, false);

    // Outdated installs get upgraded
    m_string_set(game->installed, "0.9");
    game->updated = true;
    const bool upgraded = game_set_installed(game, true);
    m_string_t upgraded_version;
    m_string_init_set(upgraded_version, game->installed);
    const bool upgraded_cleared = !game->updated;
    game_free(game);

    CHECK(installed);
    CHECK_MSTR(installed_version, "1.0");
    CHECK(updated_cleared);
    CHECK(!installed_again);
    CHECK(uninstalled);
    CHECK(!uninstalled_again);
    CHECK(upgraded);
    CHECK_MSTR(upgraded_version, "1.0");
    CHECK(upgraded_cleared);
    m_string_clear(installed_version);
    m_string_clear(upgraded_version);
}

TEST(playtime_format) {
    const struct {
        float64_t playtime;
        const char* text;
    } cases[] = {
        {0.0, ""},
        {0.5, "<1m"},
        {59.9, "<1m"},
        {60.0, "1m"},
        {3599.0, "59m"},
        {3600.0, "1.0h"},
        {5400.0, "1.5h"},
        {360000.0, "100.0h"},
    };
    for(size_t i = 0; i < ARRAY_LEN(cases); i++) {
        char buf[32];
        game_playtime_format(cases[i].playtime, buf, sizeof(buf));
        CHECK_STR(buf, cases[i].text);
    }
}

TEST(unknown_tags_join) {
    game_ptr_dict_t games;
    game_ptr_dict_init(games);
    game_t* a = game_init();
    game_t* b = game_init();
    m_string_set(*m_string_list_push_back_new(a->unknown_tags), "x");
    m_string_set(*m_string_list_push_back_new(a->unknown_tags), "y");
    m_string_set(*m_string_list_push_back_new(b->unknown_tags), "y");
    game_ptr_dict_set_at(games, 1, a);
    game_ptr_dict_set_at(games, 2, b);
    m_string_t out;
    m_string_init(out);

    game_unknown_tags_join(games, out);
    // Dict order isn't fixed, so check each is there once
    const bool lines = m_string_size(out) == 3 && m_string_get_char(out, 1) == '\n';
    const bool both = m_string_search_cstr(out, "x") != M_STRING_FAILURE &&
                      m_string_search_cstr(out, "y") != M_STRING_FAILURE;

    m_string_clear(out);
    game_ptr_dict_clear(games);
    game_free(a);
    game_free(b);
    CHECK(lines);
    CHECK(both);
}

TEST(tags_sorted) {
    const game_tag_t* tags;
    const size_t count = game_tags_sorted(&tags);
    size_t named = 0;
    for(game_tag_t tag = 1; tag < _GAME_TAG_MAX; tag++) {
        named += game_tag[tag].name != NULL;
    }
    CHECK_INT(count, named);
    CHECK_INT(tags[0], GAME_TAG_2D_GAME);
    for(size_t i = 1; i < count; i++) {
        CHECK(strcmp(game_tag[tags[i - 1]].name, game_tag[tags[i]].name) < 0);
    }
    // Same list on later calls
    const game_tag_t* again;
    CHECK_INT(game_tags_sorted(&again), count);
    CHECK(again == tags);
}

TEST(url_format) {
    game_t* game = game_init();
    m_string_set(game->name, "Some Game");
    m_string_set(game->url, "https://f95zone.to/threads/1/");
    m_string_t plain;
    m_string_init(plain);
    game_url_format(game, false, plain);
    m_string_t bbcode;
    m_string_init(bbcode);
    game_url_format(game, true, bbcode);
    game_free(game);

    CHECK_MSTR(plain, "https://f95zone.to/threads/1/");
    CHECK_MSTR(bbcode, "[URL='https://f95zone.to/threads/1/']Some Game[/URL]");
    m_string_clear(plain);
    m_string_clear(bbcode);
}

TEST(timeline_event_format) {
    game_timeline_event_t event;
    game_timeline_event_init(event);
    m_string_t out;
    m_string_init(out);

    event->type = GAME_TIMELINE_EVENT_CHANGED_VERSION;
    m_string_list_push_back(event->arguments, M_STRING_CTE("1.0"));
    game_timeline_event_format(&event, out);
    CHECK_MSTR(out, "Version changed from \"1.0\" to \"?\"");
    m_string_list_push_back(event->arguments, M_STRING_CTE("2.0"));
    m_string_list_push_back(event->arguments, M_STRING_CTE("extra"));
    game_timeline_event_format(&event, out);
    CHECK_MSTR(out, "Version changed from \"1.0\" to \"2.0\"");
    event->type = GAME_TIMELINE_EVENT_ADDED;
    game_timeline_event_format(&event, out);
    CHECK_MSTR(out, "Added to the library");

    m_string_clear(out);
    game_timeline_event_clear(event);
}

// Shown in the info popup like Python's enum member names
TEST(status_names) {
    for(game_status_t status = 1; status < _GAME_STATUS_MAX; status++) {
        CHECK(game_status[status].name != NULL);
    }
    CHECK_STR(game_status[GAME_STATUS_ON_HOLD].name, "OnHold");
}

// Every valid type once, grouped by category
TEST(types_ordered) {
    size_t valid = 0;
    for(game_type_t type = 1; type < _GAME_TYPE_MAX; type++) {
        valid += game_type_is_valid(type);
    }
    CHECK_INT(game_types_ordered_count, valid);
    CHECK_INT(game_types_ordered[0], GAME_TYPE_ADRIFT);
    for(size_t i = 1; i < game_types_ordered_count; i++) {
        CHECK(
            game_type[game_types_ordered[i - 1]].category <=
            game_type[game_types_ordered[i]].category);
    }
}

TEST(last_check_before) {
    CHECK(game_last_check_before("10.1.1", "10.1.0"));
    CHECK(!game_last_check_before("10.1.1", "10.1.1"));
    CHECK(game_last_check_before("10.1.1", ""));
    CHECK(game_last_check_before("10.1.1", NULL));
    CHECK(!game_last_check_before("9.0", "9"));
    CHECK(!game_last_check_before("9.0", "10.0"));
    CHECK(!game_last_check_before("10.1.1", "11"));
    CHECK(game_last_check_before("9.6.4", "9.6.3.9"));
    CHECK(!game_last_check_before("9.6.4", "9.6.4.1"));
    CHECK(game_last_check_before("10.1.1", "9.10"));
}

TEST(refresh_skips) {
    game_t* game = game_init();
    game->status = GAME_STATUS_NORMAL;
    const bool normal = game_refresh_skips(game, false, false, false);
    game->archived = true;
    const bool archived = game_refresh_skips(game, false, true, false);
    const bool archived_on = game_refresh_skips(game, true, true, false);
    game->archived = false;
    game->status = GAME_STATUS_COMPLETED;
    const bool completed = game_refresh_skips(game, true, false, false);
    const bool completed_on = game_refresh_skips(game, true, true, false);
    const bool completed_no_image = game_refresh_skips(game, true, false, true);
    game->custom = true;
    const bool custom = game_refresh_skips(game, true, true, true);
    game_free(game);
    CHECK(!normal);
    CHECK(archived);
    CHECK(!archived_on);
    CHECK(completed);
    CHECK(!completed_on);
    CHECK(!completed_no_image);
    CHECK(custom);
}

TEST(needs_full_check) {
    game_t* game = game_init();
    game->status = GAME_STATUS_NORMAL;
    game->type = GAME_TYPE_RENPY;
    game->last_full_check = 100;
    m_string_set_cstr(game->last_check_version, "12.0.0");
    m_string_set_cstr(game->image_url, "https://a/b.png");

    const bool unchanged = game_needs_full_check(game, 100, false, "12.0.0", false);
    const bool forced = game_needs_full_check(game, 100, true, "12.0.0", false);
    const bool changed = game_needs_full_check(game, 101, false, "12.0.0", false);
    const bool image = game_needs_full_check(game, 100, false, "12.0.0", true);
    m_string_set_cstr(game->image_url, "missing");
    const bool image_gone = game_needs_full_check(game, 100, false, "12.0.0", true);

    // Unknown values are checked again by newer versions
    game->type = GAME_TYPE_UNKNOWN;
    const bool unknown_same = game_needs_full_check(game, 100, false, "12.0.0", false);
    const bool unknown_new = game_needs_full_check(game, 100, false, "12.0.1", false);
    game->type = GAME_TYPE_RENPY;
    const bool known_new = game_needs_full_check(game, 100, false, "12.0.1", false);

    game->status = GAME_STATUS_UNCHECKED;
    const bool unchecked = game_needs_full_check(game, 100, false, "12.0.0", false);
    game->status = GAME_STATUS_NORMAL;
    m_string_set_cstr(game->last_check_version, "10.1.0");
    const bool old = game_needs_full_check(game, 100, false, "12.0.0", false);
    game_free(game);

    CHECK(!unchanged);
    CHECK(forced);
    CHECK(changed);
    CHECK(image);
    CHECK(!image_gone);
    CHECK(!unknown_same);
    CHECK(unknown_new);
    CHECK(!known_new);
    CHECK(unchecked);
    CHECK(old);
}

TEST(check_float_format) {
    m_string_t out;
    m_string_init(out);
    game_check_float_format(4.5f, out);
    CHECK_MSTR(out, "4.5");
    game_check_float_format(4.0f, out);
    CHECK_MSTR(out, "4.0");
    game_check_float_format(4.2f, out);
    CHECK_MSTR(out, "4.2");
    game_check_float_format(0.0f, out);
    CHECK_MSTR(out, "0.0");
    game_check_float_format(3.33f, out);
    CHECK_MSTR(out, "3.33");
    m_string_clear(out);
}

// Checked by version 12.0.0 before, with a thread that has nothing new
static void check_env_init(game_t** game, f95indexer_thread_t* thread) {
    *game = game_init();
    game_t* g = *game;
    g->id = 5;
    m_string_set_cstr(g->name, "Game");
    m_string_set_cstr(g->version, "0.4");
    m_string_set_cstr(g->developer, "Dev");
    g->type = GAME_TYPE_RENPY;
    g->status = GAME_STATUS_NORMAL;
    g->last_full_check = 100;
    m_string_set_cstr(g->last_check_version, "12.0.0");
    g->score = 4.0f;
    g->votes = 10;
    m_bitset_set_at(g->tags, 1, true);
    m_string_set_cstr(g->image_url, "https://a/b.png");

    f95indexer_thread_init(thread);
    thread->has_data = true;
    m_string_set(thread->name, g->name);
    m_string_set(thread->version, g->version);
    m_string_set(thread->developer, g->developer);
    thread->type = g->type;
    thread->status = g->status;
    thread->score = g->score;
    thread->votes = g->votes;
    m_bitset_set(thread->tags, g->tags);
    m_string_set(thread->image_url, g->image_url);
}

static game_timeline_event_type_t check_event_type(game_check_result_t* result, size_t i) {
    size_t n = 0;
    for each(game_timeline_event_t*, event, game_timeline_event_list_t, result->events) {
        if(n++ == i) return (*event)->type;
    }
    return 0;
}

static const char* check_event_arg(game_check_result_t* result, size_t i, size_t arg) {
    size_t n = 0;
    for each(game_timeline_event_t*, event, game_timeline_event_list_t, result->events) {
        if(n++ != i) continue;
        size_t a = 0;
        for each(m_string_t*, str, m_string_list_t, (*event)->arguments) {
            if(a++ == arg) return m_string_get_cstr(*str);
        }
    }
    return "";
}

TEST(apply_thread_nothing_new) {
    game_t* game;
    f95indexer_thread_t thread;
    check_env_init(&game, &thread);
    game_check_result_t result;
    game_check_result_init(&result);

    game_apply_thread(game, &thread, 200, "12.0.0", false, &result);
    const size_t events = game_timeline_event_list_size(result.events);
    const bool updated = result.updated || game->updated;
    const bool fetch_image = result.fetch_image;
    const timestamp_t last_full_check = game->last_full_check;
    const bool url = m_string_equal_cstr_p(game->url, "https://f95zone.to/threads/5");

    game_check_result_clear(&result);
    f95indexer_thread_clear(&thread);
    game_free(game);
    CHECK_INT(events, 0);
    CHECK(!updated);
    CHECK(!fetch_image);
    CHECK_INT(last_full_check, 200);
    CHECK(url);
}

TEST(apply_thread_changes) {
    game_t* game;
    f95indexer_thread_t thread;
    check_env_init(&game, &thread);
    game_check_result_t result;
    game_check_result_init(&result);
    m_string_set_cstr(game->finished, "0.4");
    m_string_set_cstr(thread.name, "New Game");
    m_string_set_cstr(thread.version, "0.5");
    m_string_set_cstr(thread.developer, "New Dev");
    thread.type = GAME_TYPE_UNITY;
    thread.status = GAME_STATUS_COMPLETED;
    thread.score = 4.5f;
    thread.votes = 12;
    m_bitset_set_at(thread.tags, 1, false);
    m_bitset_set_at(thread.tags, 3, true);
    m_bitset_set_at(thread.tags, 4, true);
    m_string_set_cstr(thread.image_url, "https://a/c.png");

    game_apply_thread(game, &thread, 200, "12.0.0", false, &result);
    const size_t events = game_timeline_event_list_size(result.events);
    const game_timeline_event_type_t order[] = {
        check_event_type(&result, 0),
        check_event_type(&result, 1),
        check_event_type(&result, 2),
        check_event_type(&result, 3),
        check_event_type(&result, 4),
        check_event_type(&result, 5),
        check_event_type(&result, 6),
        check_event_type(&result, 7),
    };
    char args[256];
    snprintf(
        args,
        sizeof(args),
        "%s|%s|%s|%s|%s,%s,%s,%s|%s|%s|%s",
        check_event_arg(&result, 0, 1),
        check_event_arg(&result, 1, 1),
        check_event_arg(&result, 2, 0),
        check_event_arg(&result, 3, 0),
        check_event_arg(&result, 4, 0),
        check_event_arg(&result, 4, 1),
        check_event_arg(&result, 4, 2),
        check_event_arg(&result, 4, 3),
        check_event_arg(&result, 5, 0),
        check_event_arg(&result, 6, 0),
        check_event_arg(&result, 7, 1));
    const bool popup = result.updated && m_string_equal_cstr_p(result.old_name, "Game") &&
                       m_string_equal_cstr_p(result.old_version, "0.4") &&
                       result.old_status == GAME_STATUS_NORMAL;
    const bool flagged = game->updated;
    const bool finished_kept = m_string_equal_cstr_p(game->finished, "0.4");
    const bool image = result.fetch_image &&
                       m_string_equal_cstr_p(game->image_url, "https://a/c.png");

    game_check_result_clear(&result);
    f95indexer_thread_clear(&thread);
    game_free(game);
    CHECK_INT(events, 8);
    CHECK_INT(order[0], GAME_TIMELINE_EVENT_CHANGED_DEVELOPER);
    CHECK_INT(order[1], GAME_TIMELINE_EVENT_CHANGED_TYPE);
    CHECK_INT(order[2], GAME_TIMELINE_EVENT_TAGS_ADDED);
    CHECK_INT(order[3], GAME_TIMELINE_EVENT_TAGS_REMOVED);
    CHECK_INT(order[4], GAME_TIMELINE_EVENT_SCORE_INCREASED);
    CHECK_INT(order[5], GAME_TIMELINE_EVENT_CHANGED_NAME);
    CHECK_INT(order[6], GAME_TIMELINE_EVENT_CHANGED_STATUS);
    CHECK_INT(order[7], GAME_TIMELINE_EVENT_CHANGED_VERSION);
    CHECK_STR(args, "New Dev|Unity|3d game, 3dcg|2d game|4.0,10,4.5,12|Game|Normal|0.5");
    CHECK(popup);
    CHECK(flagged);
    CHECK(finished_kept);
    CHECK(image);
}

TEST(apply_thread_first_check) {
    // Just added, with installed marked while the version was still empty
    game_t* game = game_init();
    game->id = 5;
    game->status = GAME_STATUS_UNCHECKED;
    f95indexer_thread_t thread;
    f95indexer_thread_init(&thread);
    thread.has_data = true;
    m_string_set_cstr(thread.name, "Game");
    thread.status = GAME_STATUS_NORMAL;
    thread.score = 4.0f;
    m_string_set_cstr(thread.developer, "Dev");
    game_check_result_t result;
    game_check_result_init(&result);

    game_apply_thread(game, &thread, 200, "12.0.0", false, &result);
    const size_t events = game_timeline_event_list_size(result.events);
    const bool updated = result.updated || game->updated;
    const bool version = m_string_equal_cstr_p(game->version, "N/A");
    const bool installed = m_string_equal_cstr_p(game->installed, "N/A");
    const bool finished = m_string_equal_cstr_p(game->finished, "N/A");

    game_check_result_clear(&result);
    f95indexer_thread_clear(&thread);
    game_free(game);
    CHECK_INT(events, 0);
    CHECK(!updated);
    CHECK(version);
    CHECK(installed);
    CHECK(finished);
}

TEST(apply_thread_archived_and_errors) {
    game_t* game;
    f95indexer_thread_t thread;
    check_env_init(&game, &thread);
    game_check_result_t result;
    game_check_result_init(&result);
    game->archived = true;
    m_string_set_cstr(thread.version, "0.5");
    m_string_set_cstr(thread.index_error, "SOME_ERROR");
    m_string_push_back(*m_string_list_push_back_new(thread.unknown_tags), 'x');

    // Still in the timeline, but archived games aren't updates
    game_apply_thread(game, &thread, 200, "12.0.0", false, &result);
    const size_t events = game_timeline_event_list_size(result.events);
    const bool updated = result.updated || game->updated;
    const timestamp_t last_full_check = game->last_full_check;
    const bool unknown_tags_flag = game->unknown_tags_flag;

    // Same unknown tags again don't flag it
    game->unknown_tags_flag = false;
    game_check_result_clear(&result);
    game_check_result_init(&result);
    game_apply_thread(game, &thread, 300, "12.0.0", false, &result);
    const bool flagged_again = game->unknown_tags_flag;

    game_check_result_clear(&result);
    f95indexer_thread_clear(&thread);
    game_free(game);
    CHECK_INT(events, 1);
    CHECK(!updated);
    CHECK_INT(last_full_check, 100);
    CHECK(unknown_tags_flag);
    CHECK(!flagged_again);
}

TEST(apply_thread_breaking_changes) {
    game_t* game;
    f95indexer_thread_t thread;
    check_env_init(&game, &thread);
    game_check_result_t result;
    game_check_result_init(&result);

    // Before 10.1.1 versions were parsed differently, so a new version isn't an update
    m_string_set_cstr(game->last_check_version, "10.0");
    m_string_set_cstr(game->installed, "0.4");
    m_string_set_cstr(thread.version, "v0.4");
    game_apply_thread(game, &thread, 200, "12.0.0", false, &result);
    const bool updated = result.updated || game->updated;
    const bool installed = m_string_equal_cstr_p(game->installed, "v0.4");
    const size_t events = game_timeline_event_list_size(result.events);
    const bool version = m_string_equal_cstr_p(game->last_check_version, "12.0.0");

    // Before 9.0 images were kept, custom ones always are
    game_check_result_clear(&result);
    game_check_result_init(&result);
    m_string_set_cstr(game->last_check_version, "8.0");
    m_string_set_cstr(thread.image_url, "https://a/c.png");
    game_apply_thread(game, &thread, 200, "12.0.0", false, &result);
    const bool kept_old = !result.fetch_image;
    game_check_result_clear(&result);
    game_check_result_init(&result);
    m_string_set_cstr(game->image_url, "custom");
    game_apply_thread(game, &thread, 200, "12.0.0", false, &result);
    const bool kept_custom = !result.fetch_image &&
                             m_string_equal_cstr_p(game->image_url, "custom");
    game_check_result_clear(&result);
    game_check_result_init(&result);
    game_apply_thread(game, &thread, 200, "12.0.0", true, &result);
    const bool missing = result.fetch_image;

    game_check_result_clear(&result);
    f95indexer_thread_clear(&thread);
    game_free(game);
    CHECK(!updated);
    CHECK(installed);
    CHECK_INT(events, 0);
    CHECK(version);
    CHECK(kept_old);
    CHECK(kept_custom);
    CHECK(missing);
}
