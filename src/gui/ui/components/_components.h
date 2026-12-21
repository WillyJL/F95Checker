#pragma once

#include "../../gui.h"

void gui_ui_bottom_bar(gui_t* gui);
void gui_ui_game_icons(gui_t* gui, game_t* game);
void gui_ui_game_row(gui_t* gui, game_t* game);
void gui_ui_games_grid(gui_t* gui);
void gui_ui_games_kanban(gui_t* gui);
void gui_ui_games_list(gui_t* gui);
// Asks for confirmation if the settings or the count want it
void gui_ui_games_remove(gui_t* gui, game_t* const* games, size_t count);
void gui_ui_side_bar(gui_t* gui);
void gui_ui_tab_bar(gui_t* gui);
