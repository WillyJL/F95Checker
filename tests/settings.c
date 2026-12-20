#define TEST_SUITE "settings"
#include "test.h"

#include "settings/settings.h"

TEST(manual_sort_list_resolve) {
    game_ptr_dict_t games;
    game_ptr_dict_init(games);
    game_t* a = game_init();
    a->id = 1;
    game_ptr_dict_set_at(games, a->id, a);
    game_t* b = game_init();
    b->id = 2;
    game_ptr_dict_set_at(games, b->id, b);

    settings_t* settings = settings_init();
    game_id_array_push_back(settings->_manual_sort_list_temp, 2);
    game_id_array_push_back(settings->_manual_sort_list_temp, 99);
    game_id_array_push_back(settings->_manual_sort_list_temp, 1);
    settings_after_games_load(settings, games);

    CHECK_INT(game_ptr_array_size(settings->manual_sort_list), 2);
    CHECK(*game_ptr_array_get(settings->manual_sort_list, 0) == b);
    CHECK(*game_ptr_array_get(settings->manual_sort_list, 1) == a);

    settings_free(settings);
    game_free(a);
    game_free(b);
    game_ptr_dict_clear(games);
}
