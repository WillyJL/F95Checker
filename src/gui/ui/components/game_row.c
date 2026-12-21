#include "../_ui.h"

#include "_games_list.h"

void gui_ui_game_row(gui_t* gui, game_t* game) {
    ImGui_PushIDInt(game->id);

    // Base row height with a buttom to align the following text calls to center vertically
    ImGui_TableSetColumnIndex(GAMES_LIST_COLUMN_SEPARATOR);
    ImGui_ButtonEx("###game_row", (ImVec2){FLT_MIN, 0});

    for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
        if(!gui->ui_state.columns_enabled[col]) continue;
        ImGui_TableSetColumnIndex(col);

        switch(col) {
        case _GAMES_LIST_COLUMN_MAX:
        case GAMES_LIST_COLUMN_MANUAL_SORT:
        case GAMES_LIST_COLUMN_VERSION:
        case GAMES_LIST_COLUMN_FINISHED_VERSION:
        case GAMES_LIST_COLUMN_INSTALLED_VERSION:
        case GAMES_LIST_COLUMN_STATUS_AFTER_NAME:
        case GAMES_LIST_COLUMN_SEPARATOR:
            // Ghost columns
            break;
        case GAMES_LIST_COLUMN_LAUNCH_BUTTON:
            gui_ui_game_launch_button(gui, game);
            break;
        case GAMES_LIST_COLUMN_TYPE:
            gui_ui_game_type(gui, game);
            break;
        case GAMES_LIST_COLUMN_NAME:
            if(gui->app->settings->show_remove_btn) {
                gui_ui_game_remove_button(gui, game);
                ImGui_SameLine();
            }
            gui_ui_game_icons(gui, game);
            gui_ui_game_name(gui, game);
            break;
        case GAMES_LIST_COLUMN_DEVELOPER:
            gui_ui_game_developer(gui, game);
            break;
        case GAMES_LIST_COLUMN_LAST_UPDATED:
            gui_ui_game_last_updated(gui, game);
            break;
        case GAMES_LIST_COLUMN_LAST_LAUNCHED:
            gui_ui_game_last_launched(gui, game);
            break;
        case GAMES_LIST_COLUMN_ADDED_ON:
            gui_ui_game_added_on(gui, game);
            break;
        case GAMES_LIST_COLUMN_FINISHED_CHECKBOX:
            gui_ui_game_finished_checkbox(gui, game);
            break;
        case GAMES_LIST_COLUMN_INSTALLED_CHECKBOX:
            gui_ui_game_installed_checkbox(gui, game);
            break;
        case GAMES_LIST_COLUMN_RATING:
            gui_ui_game_rating(gui, game);
            break;
        case GAMES_LIST_COLUMN_NOTES:
            gui_ui_game_notes(gui, game);
            break;
        case GAMES_LIST_COLUMN_OPEN_URL_BUTTON:
            gui_ui_game_open_url_button(gui, game);
            break;
        case GAMES_LIST_COLUMN_COPY_URL_BUTTON:
            gui_ui_game_copy_url_button(gui, game);
            break;
        case GAMES_LIST_COLUMN_OPEN_FOLDER_BUTTON:
            gui_ui_game_open_folder_button(gui, game);
            break;
        case GAMES_LIST_COLUMN_STATUS_OWN_COLUMN:
            gui_ui_game_status(gui, game);
            break;
        case GAMES_LIST_COLUMN_SCORE:
            gui_ui_game_score(gui, game);
            break;
        case GAMES_LIST_COLUMN_PLAYTIME:
            gui_ui_game_playtime(gui, game);
            break;
        }
    }

    // FIXME: implement row hitbox and click events

    ImGui_PopID();
}
