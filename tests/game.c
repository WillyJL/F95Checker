#define TEST_SUITE "game"
#include "test.h"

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
