#include "../_ui.h"

// Selected games of the current tab, in the order they are shown
static void gui_ui_game_context_menu_selected(gui_t* gui, game_ptr_array_ptr out) {
    game_ptr_array_t* shown = game_index_get(
        gui->ui_state.game_index,
        gui->ui_state.current_tab == NULL ? TAB_ID_NULL : gui->ui_state.current_tab->id);
    if(shown == NULL) return;
    for each(game_ptr*, game, game_ptr_array_t, *shown) {
        if(game_selection_contains(&gui->ui_state.selection, (*game)->id)) {
            game_ptr_array_push_back(out, *game);
        }
    }
}

static void gui_ui_game_context_menu_copy_urls(gui_t* gui, game_ptr_array_ptr games) {
    m_string_t text;
    m_string_init(text);
    m_string_t url;
    m_string_init(url);
    for each(game_ptr*, game, game_ptr_array_t, games) {
        if(m_string_empty_p((*game)->url)) continue;
        game_url_format(*game, gui->app->settings->copy_urls_as_bbcode, url);
        if(!m_string_empty_p(text)) {
            m_string_push_back(text, '\n');
        }
        m_string_cat(text, url);
    }
    ImGui_SetClipboardText(m_string_get_cstr(text));
    m_string_clear(url);
    m_string_clear(text);
}

// Set and unset buttons, for things that are checkboxes with a single game
static bool gui_ui_game_context_menu_set_buttons(const char* label, bool* value) {
    bool clicked = false;
    if(ImGui_SmallButton(mdi_check "###set")) {
        *value = true;
        clicked = true;
    }
    ImGui_SameLine();
    if(ImGui_SmallButton(mdi_close "###unset")) {
        *value = false;
        clicked = true;
    }
    ImGui_SameLine();
    ImGui_Text("%s ", label);
    return clicked;
}

static void gui_ui_game_context_menu_rating(gui_t* gui, game_ptr_array_ptr games) {
    ImGui_TextUnformatted("Set:");
    ImGui_SameLine();
    float32_t rating = -1.0f;
    if(ImGui_SmallButton(mdi_close)) {
        rating = 0.0f;
    }
    ImGui_SameLine();
    const bool done = gui_ui_rating(gui, "###game_rating", &rating);
    for each(game_ptr*, game, game_ptr_array_t, games) {
        if(rating >= 0.0f) {
            (*game)->rating = rating;
        }
        if(done || rating == 0.0f) {
            app_game_changed(gui->app, *game, DB_GAMES_COLUMN_rating);
        }
    }
}

static void gui_ui_game_context_menu_archive(gui_t* gui, game_t* game, bool archived) {
    if(game->archived == archived) return;
    game->archived = archived;
    app_game_changed(gui->app, game, DB_GAMES_COLUMN_archived);
    if(archived && game->updated) {
        game->updated = false;
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_updated);
    }
}

void gui_ui_game_context_menu(gui_t* gui, game_t* game) {
    game_ptr_array_t games;
    game_ptr_array_init(games);
    if(game != NULL) {
        game_ptr_array_push_back(games, game);
    } else {
        gui_ui_game_context_menu_selected(gui, games);
        ImGui_Text("Selected games: %zu", game_ptr_array_size(games));
    }

    // TODO: more info popup
    ImGui_SelectableEx(
        mdi_information_outline " More Info",
        false,
        ImGuiSelectableFlags_Disabled,
        (ImVec2){});
    // TODO: full recheck
    ImGui_SelectableEx(
        mdi_reload_alert " Full Recheck",
        false,
        ImGuiSelectableFlags_Disabled,
        (ImVec2){});
    ImGui_Separator();

    // TODO: launch games and open threads
    ImGui_SelectableEx(mdi_play " Play", false, ImGuiSelectableFlags_Disabled, (ImVec2){});
    ImGui_SelectableEx(
        mdi_open_in_new " Open Thread",
        false,
        ImGuiSelectableFlags_Disabled,
        (ImVec2){});
    if(ImGui_Selectable(mdi_content_copy " Copy Link")) {
        gui_ui_game_context_menu_copy_urls(gui, games);
    }
    ImGui_Separator();

    // TODO: add executables and open folders
    ImGui_SelectableEx(
        mdi_folder_edit_outline " Add Exe",
        false,
        ImGuiSelectableFlags_Disabled,
        (ImVec2){});
    const bool no_executables = game != NULL && m_string_list_empty_p(game->executables);
    if(ImGui_SelectableEx(
           mdi_folder_remove_outline " Clear Exes",
           false,
           no_executables ? ImGuiSelectableFlags_Disabled : ImGuiSelectableFlags_None,
           (ImVec2){})) {
        for each(game_ptr*, it, game_ptr_array_t, games) {
            m_string_list_reset((*it)->executables);
            app_game_changed(gui->app, *it, DB_GAMES_COLUMN_executables);
        }
    }
    ImGui_SelectableEx(
        mdi_folder_open_outline " Open Folder",
        false,
        ImGuiSelectableFlags_Disabled,
        (ImVec2){});
    ImGui_Separator();

    // Setting many at once doesn't add timeline events to the games that already were
    if(game != NULL) {
        gui_ui_game_finished_checkbox(gui, game, mdi_flag_checkered " Finished");
        gui_ui_game_installed_checkbox(gui, game, mdi_download " Installed");
    } else {
        bool value;
        ImGui_PushID("finished");
        if(gui_ui_game_context_menu_set_buttons(mdi_flag_checkered " Finished", &value)) {
            for each(game_ptr*, it, game_ptr_array_t, games) {
                gui_ui_game_set_finished(gui, *it, value);
            }
        }
        ImGui_PopID();
        ImGui_PushID("installed");
        if(gui_ui_game_context_menu_set_buttons(mdi_download " Installed", &value)) {
            for each(game_ptr*, it, game_ptr_array_t, games) {
                gui_ui_game_set_installed(gui, *it, value);
            }
        }
        ImGui_PopID();
    }
    ImGui_Separator();

    if(game != NULL) {
        gui_ui_game_rating(gui, game);
    } else {
        gui_ui_game_context_menu_rating(gui, games);
    }
    // TODO: labels and tabs
    ImGui_BeginMenuEx(mdi_label_multiple_outline " Labels", false);
    ImGui_BeginMenuEx(mdi_tab " Move to Tab", false);
    ImGui_Separator();

    if(game != NULL) {
        if(ImGui_Selectable(
               game->archived ? mdi_archive_off_outline " Unarchive" :
                                mdi_archive_outline " Archive")) {
            gui_ui_game_context_menu_archive(gui, game, !game->archived);
        }
    } else {
        bool value;
        ImGui_PushID("archived");
        if(gui_ui_game_context_menu_set_buttons(mdi_archive_outline " Archive", &value)) {
            for each(game_ptr*, it, game_ptr_array_t, games) {
                gui_ui_game_context_menu_archive(gui, *it, value);
            }
        }
        ImGui_PopID();
    }
    if(ImGui_Selectable(mdi_trash_can_outline " Remove") && !game_ptr_array_empty_p(games)) {
        gui_ui_games_remove(gui, game_ptr_array_get(games, 0), game_ptr_array_size(games));
    }

    game_ptr_array_clear(games);
}
