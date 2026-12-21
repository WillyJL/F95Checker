#define TEST_SUITE "games_list"
#include "test.h"

#include "gui/ui/_ui.h"
#include "gui/ui/components/_games_list.h"

TEST(versions_format) {
    game_t* game = game_init();
    m_string_set(game->version, "3");
    m_string_set(game->installed, "2");
    m_string_set(game->finished, "1");
    m_string_t out;
    m_string_init(out);

    // Older finished and installed versions go before the latest
    gui_ui_game_versions_format(game, true, true, true, out);
    CHECK_MSTR(out, mdi_flag_checkered " 1  |  " mdi_download " 2  |  " mdi_star_shooting " 3");
    gui_ui_game_versions_format(game, true, false, false, out);
    CHECK_MSTR(out, mdi_star_shooting " 3");
    gui_ui_game_versions_format(game, false, true, true, out);
    CHECK_MSTR(out, mdi_flag_checkered " 1  |  " mdi_download " 2");
    gui_ui_game_versions_format(game, false, false, false, out);
    CHECK_MSTR(out, "");

    // Finished what is installed, so only one of them
    m_string_set(game->finished, "2");
    gui_ui_game_versions_format(game, true, true, true, out);
    CHECK_MSTR(out, mdi_download " 2  |  " mdi_star_shooting " 3");
    gui_ui_game_versions_format(game, false, true, true, out);
    CHECK_MSTR(out, mdi_flag_checkered " 2");
    gui_ui_game_versions_format(game, false, false, true, out);
    CHECK_MSTR(out, mdi_download " 2");

    // Up to date shows only the latest
    m_string_set(game->installed, "3");
    m_string_set(game->finished, "3");
    gui_ui_game_versions_format(game, true, true, true, out);
    CHECK_MSTR(out, mdi_star_shooting " 3");

    m_string_clear(out);
    game_free(game);
}
