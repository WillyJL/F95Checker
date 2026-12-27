#include "../_ui.h"

// Selected games of the current tab, in the order they are shown
static void gui_ui_game_context_menu_selected(gui_t* gui, game_ptr_array_ptr out) {
    game_ptr_array_t* shown = gui_ui_shown_games(gui);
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

void gui_ui_game_labels_select(gui_t* gui, game_t* game, game_ptr_array_ptr games) {
    if(label_list_empty_p(gui->app->labels)) {
        ImGui_TextDisabled("Make some labels first!");
        return;
    }
    for each(label_t*, label, label_list_t, gui->app->labels) {
        ImGui_PushIDInt((*label)->id);
        if(game != NULL) {
            bool value = app_game_label_has(game, *label);
            if(gui_ui_checkbox(gui, "###label_set", &value)) {
                if(value) {
                    app_game_label_add(gui->app, game, *label);
                } else {
                    app_game_label_remove(gui->app, game, *label);
                }
            }
        } else {
            if(ImGui_SmallButton(mdi_check "###label_add")) {
                for each(game_ptr*, it, game_ptr_array_t, games) {
                    app_game_label_add(gui->app, *it, *label);
                }
            }
            ImGui_SameLine();
            if(ImGui_SmallButton(mdi_close "###label_remove")) {
                for each(game_ptr*, it, game_ptr_array_t, games) {
                    app_game_label_remove(gui->app, *it, *label);
                }
            }
        }
        ImGui_SameLine();
        gui_ui_label(gui, *label, false);
        ImGui_PopID();
    }
}

// Selectable colored like the tab when hovered, true if clicked
static bool gui_ui_game_context_menu_tab_item(gui_t* gui, tab_ptr tab, bool current) {
    const ImColor4 color = (tab != NULL && tab->color.w != 0.0f) ?
                               tab->color :
                               gui->app->settings->style_accent;
    m_string_t name;
    m_string_init(name);
    gui_ui_tab_name(gui, tab, name);
    char id[32];
    snprintf(id, sizeof(id), "###move_tab_%d", tab != NULL ? tab->id : TAB_ID_NULL);

    ImGui_BeginDisabled(current);
    ImGui_PushStyleColor4(ImGuiCol_HeaderHovered, color);
    const ImVec2 pos = ImGui_GetCursorPos();
    const bool clicked = ImGui_Selectable(id);
    const bool hovered = ImGui_IsItemHovered(ImGuiHoveredFlags_None);
    ImGui_PopStyleColor();
    ImGui_SetCursorPos(pos);
    if(hovered) {
        ImGui_PushStyleColor4(ImGuiCol_Text, gui_ui_color_text(gui, color));
    }
    ImGui_TextUnformatted(m_string_get_cstr(name));
    if(hovered) {
        ImGui_PopStyleColor();
    }
    ImGui_EndDisabled();
    m_string_clear(name);
    return clicked;
}

void gui_ui_game_tab_select(gui_t* gui, game_t* game, game_ptr_array_ptr games) {
    const tab_ptr current = game != NULL ? game->tab : gui->ui_state.current_tab;
    tab_ptr move_to = current;
    if(gui_ui_game_context_menu_tab_item(gui, NULL, current == NULL)) {
        move_to = NULL;
    }
    for each(tab_t*, tab, tab_list_t, gui->app->tabs) {
        if(gui_ui_game_context_menu_tab_item(gui, *tab, current == *tab)) {
            move_to = *tab;
        }
    }
    if(ImGui_Selectable(mdi_tab_plus " New Tab###move_tab_new")) {
        move_to = app_tab_create(gui->app);
        gui->app->settings->display_tab = move_to;
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_display_tab);
    }

    if(move_to == current) return;
    ImGui_CloseCurrentPopup();
    if(!game_ptr_array_empty_p(games)) {
        app_games_move_to_tab(
            gui->app,
            game_ptr_array_get(games, 0),
            game_ptr_array_size(games),
            move_to);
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

    // With many games, the first one and the others to go through
    if(ImGui_SelectableEx(
           mdi_information_outline " More Info",
           false,
           game_ptr_array_empty_p(games) ? ImGuiSelectableFlags_Disabled :
                                           ImGuiSelectableFlags_None,
           (ImVec2){})) {
        game_ptr_array_ptr carousel = games;
        if(game != NULL) {
            game_ptr_array_t* shown = gui_ui_shown_games(gui);
            carousel = shown != NULL ? *shown : NULL;
        }
        gui_ui_game_info_open(gui, *game_ptr_array_get(games, 0), carousel);
    }
    if(ImGui_SelectableEx(
           mdi_reload_alert " Full Recheck",
           false,
           game_ptr_array_empty_p(games) || (game != NULL && game->custom) ?
               ImGuiSelectableFlags_Disabled :
               ImGuiSelectableFlags_None,
           (ImVec2){})) {
        gui_ui_games_recheck(gui, game_ptr_array_get(games, 0), game_ptr_array_size(games));
    }
    ImGui_Separator();

    // Like the play button when it is for one game, unlike Python also when one is selected
    m_string_t play_label;
    m_string_init_set(play_label, mdi_play " Play");
    const int32_t play_colors = game_ptr_array_size(games) == 1 ?
                                    gui_ui_game_launch_style(
                                        gui,
                                        *game_ptr_array_get(games, 0),
                                        NULL,
                                        play_label) :
                                    0;
    m_string_cat_cstr(play_label, "###play");
    const bool play = ImGui_Selectable(m_string_get_cstr(play_label));
    m_string_clear(play_label);
    ImGui_PopStyleColorEx(play_colors);
    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        for each(game_ptr*, it, game_ptr_array_t, games) {
            gui_ui_game_open_folder(gui, *it, NULL);
        }
    } else if(play) {
        for each(game_ptr*, it, game_ptr_array_t, games) {
            gui_ui_game_launch(gui, *it, NULL);
        }
    }
    if(ImGui_Selectable(mdi_open_in_new " Open Thread")) {
        for each(game_ptr*, it, game_ptr_array_t, games) {
            app_open_webpage(gui->app, m_string_get_cstr((*it)->url));
        }
    }
    if(ImGui_Selectable(mdi_content_copy " Copy Link")) {
        gui_ui_game_context_menu_copy_urls(gui, games);
    }
    ImGui_Separator();

    if(ImGui_SelectableEx(mdi_folder_edit_outline " Add Exe", false, 0, (ImVec2){})) {
        if(!game_ptr_array_empty_p(games)) {
            gui_ui_games_exe_add(gui, game_ptr_array_get(games, 0), game_ptr_array_size(games));
        }
    }
    const bool no_executables = game != NULL && m_string_list_empty_p(game->executables);
    if(ImGui_SelectableEx(
           mdi_folder_remove_outline " Clear Exes",
           false,
           no_executables ? ImGuiSelectableFlags_Disabled : ImGuiSelectableFlags_None,
           (ImVec2){})) {
        for each(game_ptr*, it, game_ptr_array_t, games) {
            app_game_exes_clear(gui->app, *it);
        }
    }
    const bool open_folder = ImGui_Selectable(mdi_folder_open_outline " Open Folder");
    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        if(!game_ptr_array_empty_p(games)) {
            gui_ui_game_exes_copy(
                gui,
                game_ptr_array_get(games, 0),
                game_ptr_array_size(games),
                NULL);
        }
    } else if(open_folder) {
        for each(game_ptr*, it, game_ptr_array_t, games) {
            gui_ui_game_open_folder(gui, *it, NULL);
        }
    }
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
                app_game_set_installed(gui->app, *it, value);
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
    if(ImGui_BeginMenu(mdi_label_multiple_outline " Labels")) {
        gui_ui_game_labels_select(gui, game, games);
        ImGui_EndMenu();
    }
    if(ImGui_BeginMenu(mdi_tab " Move to Tab")) {
        gui_ui_game_tab_select(gui, game, games);
        ImGui_EndMenu();
    }
    ImGui_Separator();

    if(game != NULL) {
        if(ImGui_Selectable(
               game->archived ? mdi_archive_off_outline " Unarchive" :
                                mdi_archive_outline " Archive")) {
            gui_ui_game_set_archived(gui, game, !game->archived);
        }
    } else {
        bool value;
        ImGui_PushID("archived");
        if(gui_ui_game_context_menu_set_buttons(mdi_archive_outline " Archive", &value)) {
            for each(game_ptr*, it, game_ptr_array_t, games) {
                gui_ui_game_set_archived(gui, *it, value);
            }
        }
        ImGui_PopID();
    }
    if(ImGui_Selectable(mdi_trash_can_outline " Remove") && !game_ptr_array_empty_p(games)) {
        gui_ui_games_remove(gui, game_ptr_array_get(games, 0), game_ptr_array_size(games));
    }

    game_ptr_array_clear(games);
}
