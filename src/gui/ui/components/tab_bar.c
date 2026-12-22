#include "../_ui.h"

#include "_games_list.h"

// Not in the index yet if it was created this frame
static size_t gui_ui_tab_games_count(gui_t* gui, tab_id_t tab_id) {
    game_ptr_array_t* games = game_index_get(gui->ui_state.game_index, tab_id);
    return games != NULL ? game_ptr_array_size(*games) : 0;
}

void gui_ui_tab_bar(gui_t* gui) {
    // Closed, possibly while the tab bar is hidden and can't switch to another
    if(gui->ui_state.current_tab != NULL) {
        bool exists = false;
        for each(tab_t*, tab, tab_list_t, gui->app->tabs) {
            exists |= *tab == gui->ui_state.current_tab;
        }
        if(!exists) {
            PLAT_LOG_T(PFX, "Shown tab is gone");
            gui->ui_state.current_tab = gui->app->settings->display_tab;
            gui->ui_state.need_game_index_rebuild = true;
        }
    }

    // Don't show tab bar
    if(tab_list_empty_p(gui->app->tabs) ||
       (gui->app->settings->filter_all_tabs && gui->ui_state.is_filtering)) {
        return;
    }

    bool select_display_tab = gui->ui_state.current_tab != gui->app->settings->display_tab;
    bool save_selected_tab = true;
    if(gui->ui_state.dragging_tab != NULL) {
        // Avoid ImGui interfering with forced reordering while dragging
        select_display_tab = true;
        save_selected_tab = false;
    } else if(game_index_empty_p(gui->ui_state.game_index)) {
        // First draw since launching, need to update index early
        // Also ImGui doesn't know yet what tab is selected
        gui->ui_state.current_tab = gui->app->settings->display_tab;
        gui_ui_games_list_tick_columns(gui, false);
        select_display_tab = true;
        save_selected_tab = false;
    }

    tab_ptr selected_tab = NULL;
    m_string_t str;
    m_string_init_set(str, "###tabbar");
    for each(tab_t*, tab, tab_list_t, gui->app->tabs) {
        // ID string changes with tab ordering, forces ImGui to reorder manually when dragging
        m_string_cat_printf(str, "_%d", (*tab)->id);
    }
    if(ImGui_BeginTabBar(m_string_get_cstr(str), ImGuiTabBarFlags_FittingPolicyScroll)) {
        size_t games_count;

        // First (Default/New) tab
        games_count = gui_ui_tab_games_count(gui, TAB_ID_NULL);
        if(games_count != 0 || !gui->app->settings->hide_empty_tabs) {
            gui_ui_tab_name(gui, NULL, str);
            m_string_cat_printf(str, " (%zu)###tab_" XSTR(TAB_ID_NULL), games_count);
            if(ImGui_BeginTabItem(
                   m_string_get_cstr(str),
                   NULL,
                   (select_display_tab && gui->app->settings->display_tab == NULL) ?
                       ImGuiTabItemFlags_SetSelected :
                       ImGuiTabItemFlags_None)) {
                selected_tab = NULL;
                ImGui_EndTabItem();
            }
        }

        // Custom tabs
        tab_ptr move_tab = NULL;
        tab_ptr move_after = NULL;
        tab_ptr prev_tab = NULL;
        for each(tab_t*, tab, tab_list_t, gui->app->tabs) {
            games_count = gui_ui_tab_games_count(gui, (*tab)->id);
            if(games_count == 0 && gui->app->settings->hide_empty_tabs) {
                continue;
            }

            // Draw the tab
            if((*tab)->color.w != 0) {
                ImGui_PushStyleColor4(ImGuiCol_Tab, gui_ui_color_alpha(gui, (*tab)->color, 0.5f));
                ImGui_PushStyleColor4(ImGuiCol_TabSelected, (*tab)->color);
                ImGui_PushStyleColor4(ImGuiCol_TabHovered, (*tab)->color);
                ImGui_PushStyleColor4(ImGuiCol_Text, gui_ui_color_text(gui, (*tab)->color));
            }
            gui_ui_tab_name(gui, *tab, str);
            m_string_cat_printf(str, " (%zu)###tab_%d", games_count, (*tab)->id);
            if(ImGui_BeginTabItem(
                   m_string_get_cstr(str),
                   NULL,
                   (select_display_tab && gui->app->settings->display_tab == *tab) ?
                       ImGuiTabItemFlags_SetSelected :
                       ImGuiTabItemFlags_None)) {
                selected_tab = *tab;
                ImGui_EndTabItem();
            }
            if((*tab)->color.w != 0) {
                ImGui_PopStyleColorEx(4);
            }

            // Drag reordering
            if(gui->ui_state.dragging_tab == *tab &&
               ImGui_IsMouseReleased(ImGuiMouseButton_Left)) {
                gui->ui_state.dragging_tab = NULL;
            } else if(ImGui_IsItemActive() || gui->ui_state.dragging_tab == *tab) {
                float32_t mouse_x = ImGui_GetMousePos().x;
                float32_t tab_left_x = ImGui_GetItemRectMin().x;
                float32_t tab_right_x = ImGui_GetItemRectMax().x;
                if(*tab != *tab_list_front(gui->app->tabs) && tab_left_x > 0 &&
                   mouse_x < tab_left_x) {
                    if(ImGui_GetMouseDragDelta(ImGuiMouseButton_Left, -1).x < 0) {
                        gui->ui_state.dragging_tab = *tab;
                        move_tab = prev_tab;
                        move_after = *tab;
                    }
                    ImGui_ResetMouseDragDelta();
                } else if(
                    *tab != *tab_list_back(gui->app->tabs) && tab_right_x > 0 &&
                    mouse_x > tab_right_x) {
                    if(ImGui_GetMouseDragDelta(ImGuiMouseButton_Left, -1).x > 0) {
                        gui->ui_state.dragging_tab = *tab;
                        tab_list_it_t next_tab_it = {*tab_it};
                        tab_list_next(next_tab_it);
                        move_tab = *tab;
                        move_after = *tab_list_ref(next_tab_it);
                    }
                    ImGui_ResetMouseDragDelta();
                }
            }

            m_string_printf(str, "###tab_%d_context", (*tab)->id);
            if(ImGui_BeginPopupContextItemEx(
                   m_string_get_cstr(str),
                   ImGuiPopupFlags_MouseButtonRight)) {
                gui_ui_tab_context_menu(gui, *tab);
                ImGui_EndPopup();
            }

            prev_tab = *tab;
        }

        // Move tabs if they were reordered by dragging
        if(move_tab != NULL && move_after != NULL) {
            app_tab_move_after(gui->app, move_tab, move_after);
        }

        ImGui_EndTabBar();
    }

    m_string_clear(str);

    // Save the currently selected tab
    if(save_selected_tab && selected_tab != gui->ui_state.current_tab) {
        game_selection_reset(&gui->ui_state.selection);
        PLAT_LOG_T(PFX, "Selected tab %d", selected_tab == NULL ? TAB_ID_NULL : selected_tab->id);
        gui->ui_state.current_tab = selected_tab;
        gui->ui_state.need_game_index_rebuild = true;
        gui->app->settings->display_tab = selected_tab;
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_display_tab);
    }
}
