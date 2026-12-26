#include "../_ui.h"

static void gui_ui_bottom_bar_display_modes(gui_t* gui) {
    for(display_mode_t mode = DISPLAY_MODE_LIST; mode <= DISPLAY_MODE_KANBAN; mode++) {
        const bool current = gui->app->settings->display_mode == mode;
        if(current) {
            ImGui_PushStyleColor4(ImGuiCol_Button, gui->style->Colors[ImGuiCol_ButtonHovered]);
        }
        if(ImGui_Button(display_mode[mode].icon) && !current) {
            gui->app->settings->display_mode = mode;
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_display_mode);
            gui->ui_state.switched_display_mode = true;
        }
        if(current) {
            ImGui_PopStyleColor();
        }
        ImGui_SameLine();
    }
}

// Typing while nothing else has the keyboard goes to the add box, returns true if it changed
static bool gui_ui_bottom_bar_capture_keys(gui_t* gui) {
    if(ImGui_IsKeyDown(ImGuiKey_LeftCtrl) && ImGui_IsKeyPressed(ImGuiKey_A)) {
        game_ptr_array_t* shown = gui_ui_shown_games(gui);
        if(shown != NULL) {
            game_selection_toggle_all(&gui->ui_state.selection, *shown);
        }
    }
    return gui_ui_capture_typing(gui, gui->ui_state.add_box_text);
}

static void gui_ui_bottom_bar_context(gui_t* gui, bool* changed) {
    if(!ImGui_BeginPopupContextItemEx("###bottombar_context", ImGuiPopupFlags_MouseButtonRight)) {
        return;
    }
    *changed = gui_ui_text_context_ex(gui, gui->ui_state.add_box_text, true, false) || *changed;
    ImGui_Separator();
    if(ImGui_Selectable(mdi_information_outline " More info")) {
        gui_ui_msgbox_push(
            gui,
            msgbox_init(
                MSGBOX_LEVEL_INFO,
                "About the bottom bar",
                "This is the filter/add bar. By typing inside it you can search your game list.\n"
                "Pressing enter will search F95zone for a matching thread and ask if you wish to\n"
                "add it to your list.\n"
                "\n"
                "When you instead paste a link to a F95zone thread, the 'Add!' button will show\n"
                "up, allowing you to add that thread to your list. When a link is detected you\n"
                "can also press enter on your keyboard to trigger the 'Add!' button."),
            NULL,
            0,
            NULL,
            NULL);
    }
    ImGui_EndPopup();
}

static void gui_ui_bottom_bar_update_valid(gui_t* gui) {
    f95zone_thread_match_array_t matches;
    f95zone_thread_match_array_init(matches);
    f95zone_extract_thread_matches(m_string_get_cstr(gui->ui_state.add_box_text), matches);
    gui->ui_state.add_box_valid = !f95zone_thread_match_array_empty_p(matches);
    f95zone_thread_match_array_clear(matches);
    // TODO: filter the list by the text, or by the thread matches
}

void gui_ui_bottom_bar(gui_t* gui) {
    m_string_ptr text = gui->ui_state.add_box_text;
    gui_ui_bottom_bar_display_modes(gui);

    const char* add_label = "Add!";
    if(gui->ui_state.add_box_valid) {
        ImGui_SetNextItemWidth(
            -(ImGui_CalcTextSize(add_label).x + 2 * gui->style->FramePadding.x) -
            gui->style->ItemSpacing.x);
    } else {
        ImGui_SetNextItemWidth(-FLT_MIN);
    }
    bool changed = false;
    if(gui_ui_is_topmost(gui) && !ImGui_IsAnyItemActive()) {
        changed = gui_ui_bottom_bar_capture_keys(gui);
    }
    const bool entered = gui_ui_input_text_ex(
                             gui,
                             "###bottombar",
                             "Type to filter the list, press enter to add a game (link/search)",
                             text,
                             ImGuiInputTextFlags_EnterReturnsTrue,
                             true) &&
                         !m_string_empty_p(text);
    changed = ImGui_IsItemEdited() || changed;
    gui_ui_bottom_bar_context(gui, &changed);

    // Escape clears the box and the selection, unless it's closing something else first
    if(gui_ui_is_topmost(gui) && !ImGui_IsAnyItemActive() && ImGui_IsKeyPressed(ImGuiKey_Escape)) {
        m_string_reset(text);
        changed = true;
        game_selection_reset(&gui->ui_state.selection);
    }
    if(changed) {
        gui_ui_bottom_bar_update_valid(gui);
    }

    if(gui->ui_state.add_box_valid) {
        ImGui_SameLine();
        if(ImGui_Button(add_label) || entered) {
            f95zone_thread_match_array_t matches;
            f95zone_thread_match_array_init(matches);
            f95zone_extract_thread_matches(m_string_get_cstr(text), matches);
            gui_ui_games_add(gui, matches, false, true);
            f95zone_thread_match_array_clear(matches);
            m_string_reset(text);
            gui_ui_bottom_bar_update_valid(gui);
        }
    } else if(entered) {
        gui_ui_search_open(gui, m_string_get_cstr(text));
        m_string_reset(text);
        gui_ui_bottom_bar_update_valid(gui);
    }
}
