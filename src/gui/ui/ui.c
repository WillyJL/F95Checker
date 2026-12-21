#include "ui.h"

#include "_ui.h"

void gui_ui_init(gui_t* gui) {
    gui->ui_state.current_tab = NULL;
    gui->ui_state.dragging_tab = NULL;
    game_index_init(gui->ui_state.game_index);
    gui->ui_state.need_game_index_rebuild = true;
    gui->ui_state.game_index_generation = gui->app->games_generation;
    gui->ui_state.is_filtering = false;
    gui->ui_state.ghost_columns_enabled_count = 0;
    gui->ui_state.prev_manual_sort = false;
    gui->ui_state.default_style = *gui->style;
    gui_ui_popups_init(gui);
}

float32_t gui_ui_size(gui_t* gui, float32_t size) {
    return size * gui->app->settings->interface_scaling;
}

ImColor4 gui_ui_color_alpha(gui_t* gui, ImColor4 color, float32_t alpha) {
    UNUSED(gui);

    ImColor4 color_alpha = color;
    color_alpha.w = alpha;
    return color_alpha;
}

ImColor4 gui_ui_color_text(gui_t* gui, ImColor4 background_color) {
    UNUSED(gui);

    // https://www.w3.org/TR/2008/REC-WCAG20-20081211/#relativeluminancedef
    static const float32_t gamma = 2.2f;
    static const float32_t threshold = 0.2176376f; // powf(0.5f, gamma)
    const float32_t luma = 0.2126f * powf(background_color.x, gamma) +
                           0.7152f * powf(background_color.y, gamma) +
                           0.0722f * powf(background_color.z, gamma);
    return luma > threshold ? (ImColor4){0.04f, 0.04f, 0.04f, 1.0f} :
                              (ImColor4){1.0f, 1.0f, 1.0f, 1.0f};
}

bool gui_ui_is_topmost(gui_t* gui) {
    UNUSED(gui);

    return !ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
}

bool gui_ui_should_close_weak_modal(gui_t* gui) {
    if(!gui_ui_is_topmost(gui)) {
        return false;
    }
    if(ImGui_Shortcut(ImGuiKey_Escape, ImGuiInputFlags_None)) {
        return true;
    }
    if(ImGui_IsMouseClicked(ImGuiMouseButton_Left)) {
        ImVec2 window_pos = ImGui_GetWindowPos();
        ImVec2 window_size = ImGui_GetWindowSize();
        // The size isn't known yet when just opened, possibly by this same click
        const float32_t min_size = gui_ui_size(gui, 50.0f);
        if(window_size.x <= min_size || window_size.y <= min_size) {
            return false;
        }
        if(!ImGui_IsMouseHoveringRectEx(
               window_pos,
               (ImVec2){window_pos.x + window_size.x, window_pos.y + window_size.y},
               false)) {
            return true;
        }
    }
    return false;
}

// Same as if the whole desktop was scaled. Python only scales text, rounding and its own sizes.
static void gui_ui_scale_styles(gui_t* gui) {
    // Dear ImGui rounds these down, they would get too thin or disappear completely
    float32_t* const lines[] = {
        &gui->style->ChildBorderSize,
        &gui->style->FrameBorderSize,
        &gui->style->InputTextCursorSize,
        &gui->style->PopupBorderSize,
        &gui->style->SeparatorSize,
        &gui->style->TabBarBorderSize,
        &gui->style->TabBarOverlineSize,
        &gui->style->TreeLinesSize,
        &gui->style->WindowBorderSize,
    };
    float32_t scaled_lines[ARRAY_LEN(lines)];
    for(size_t i = 0; i < ARRAY_LEN(lines); i++) {
        scaled_lines[i] = MAX(gui_ui_size(gui, *lines[i]), 1.0f);
    }

    ImGuiStyle_ScaleAllSizes(gui->style, gui->app->settings->interface_scaling);
    for(size_t i = 0; i < ARRAY_LEN(lines); i++) {
        *lines[i] = scaled_lines[i];
    }

    // Pixel density is handled by Dear ImGui. Display scale isn't applied on platforms where windows
    // are measured in pixels (e.g. X11), same as Python, interface scaling is there for that.
    gui->style->FontScaleMain = gui->app->settings->interface_scaling;
}

void gui_ui_apply_styles(gui_t* gui) {
    // Start over, scaling would add up otherwise. Font size is tracked by Dear ImGui while drawing.
    const float32_t font_size = gui->style->FontSizeBase;
    *gui->style = gui->ui_state.default_style;
    gui->style->FontSizeBase = font_size;

    gui->io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    gui->io->ConfigDragClickToInputText = true;
    gui->io->ConfigScrollbarScrollByPage = false;

    gui->style->ItemSpacing.x = gui->style->ItemSpacing.y;
    gui->style->ScrollbarSize = 10.0f;
    gui->style->FrameBorderSize = 1.0f;
    gui->style->Colors[ImGuiCol_ModalWindowDimBg] = (ImColor4){0.0f, 0.0f, 0.0f, 0.5f};
    gui->style->Colors[ImGuiCol_TableBorderStrong] = (ImColor4){0.0f, 0.0f, 0.0f, 0.0f};

    // clang-format off
        gui->style->Colors[ImGuiCol_ButtonActive] =
        gui->style->Colors[ImGuiCol_ButtonHovered] =
        gui->style->Colors[ImGuiCol_CheckMark] =
        gui->style->Colors[ImGuiCol_FrameBgActive] =
        gui->style->Colors[ImGuiCol_HeaderActive] =
        gui->style->Colors[ImGuiCol_HeaderHovered] =
        gui->style->Colors[ImGuiCol_NavHighlight] =
        gui->style->Colors[ImGuiCol_PlotHistogram] =
        gui->style->Colors[ImGuiCol_ResizeGripActive] =
        gui->style->Colors[ImGuiCol_ResizeGripHovered] =
        gui->style->Colors[ImGuiCol_ScrollbarGrabActive] =
        gui->style->Colors[ImGuiCol_SeparatorActive] =
        gui->style->Colors[ImGuiCol_SeparatorHovered] =
        gui->style->Colors[ImGuiCol_SliderGrab] =
        gui->style->Colors[ImGuiCol_TabSelected] =
        gui->style->Colors[ImGuiCol_TabHovered] =
        gui->style->Colors[ImGuiCol_TabDimmedSelected] =
        gui->style->Colors[ImGuiCol_TextSelectedBg] =
        gui->style->Colors[ImGuiCol_TitleBgActive] =
    gui->app->settings->style_accent;
    // clang-format on

    // clang-format off
        gui->style->Colors[ImGuiCol_FrameBgHovered] =
        gui->style->Colors[ImGuiCol_ResizeGrip] =
        gui->style->Colors[ImGuiCol_Tab] =
        gui->style->Colors[ImGuiCol_TabDimmed] =
    gui_ui_color_alpha(gui, gui->app->settings->style_accent, 0.25f);
    // clang-format on

    // clang-format off
        gui->style->Colors[ImGuiCol_TableHeaderBg] =
        gui->style->Colors[ImGuiCol_TableRowBgAlt] =
    gui->app->settings->style_alt_bg;
    // clang-format on

    // clang-format off
        gui->style->Colors[ImGuiCol_Button] =
        gui->style->Colors[ImGuiCol_ChildBg] =
        gui->style->Colors[ImGuiCol_FrameBg] =
        gui->style->Colors[ImGuiCol_Header] =
        gui->style->Colors[ImGuiCol_PopupBg] =
        gui->style->Colors[ImGuiCol_ScrollbarBg] =
        gui->style->Colors[ImGuiCol_SliderGrabActive] =
        gui->style->Colors[ImGuiCol_TitleBg] =
        gui->style->Colors[ImGuiCol_WindowBg] =
    gui->app->settings->style_bg;
    // clang-format on

    // clang-format off
        gui->style->Colors[ImGuiCol_Border] =
        gui->style->Colors[ImGuiCol_Separator] =
    gui->app->settings->style_border;
    // clang-format on

    // clang-format off
        gui->style->ChildRounding =
        gui->style->FrameRounding =
        gui->style->GrabRounding =
        gui->style->PopupRounding =
        gui->style->ScrollbarRounding =
        gui->style->TabRounding =
        gui->style->WindowRounding =
    (float32_t)gui->app->settings->style_corner_radius;
    // clang-format on

    // clang-format off
        gui->style->Colors[ImGuiCol_Text] =
    gui->app->settings->style_text;
    // clang-format on

    // clang-format off
        gui->style->Colors[ImGuiCol_TextDisabled] =
    gui->app->settings->style_text_dim;
    // clang-format on

    gui_ui_scale_styles(gui);
}

void gui_ui_draw(gui_t* gui) {
    const float32_t sidebar_width = gui_ui_size(gui, 250.0f);

    // Main pane

    ImGui_BeginChild(
        "###main_frame",
        (ImVec2){-sidebar_width, 0.0f},
        ImGuiChildFlags_None,
        ImGuiWindowFlags_None);

    gui_ui_tab_bar(gui);

    switch(gui->app->settings->display_mode) {
    default:
    case DISPLAY_MODE_LIST:
        gui_ui_games_list(gui);
        break;
    case DISPLAY_MODE_GRID:
        gui_ui_games_grid(gui);
        break;
    case DISPLAY_MODE_KANBAN:
        gui_ui_games_kanban(gui);
        break;
    }

    gui_ui_bottom_bar(gui);

    ImGui_EndChild();

    ImGui_SameLineEx(0.0f, gui->style->ItemSpacing.x);

    // Sidebar

    ImGui_BeginChild(
        "###sidebar_frame",
        (ImVec2){sidebar_width - gui->style->ItemSpacing.x + 1.0f, 0.0f},
        ImGuiChildFlags_None,
        ImGuiWindowFlags_None);

    gui_ui_side_bar(gui);

    ImGui_EndChild();

    // FIXME: status/watermark text

    // TODO: when hidden, skip temporary errors and notify about others like Python
    msgbox_t* msgbox;
    while((msgbox = app_msgbox_pop(gui->app)) != NULL) {
        gui_ui_msgbox_push(gui, msgbox, NULL, 0, NULL, NULL);
    }
    gui_ui_popups(gui);

    return;

    ImGui_Text("Hello, World!");

    ImGui_Text("Version: " PLAT_APP_VERSION " WIP");

    ImGui_Text("FPS: %.1f", (float64_t)gui->io->Framerate);

    ImGui_Spacing();

    ImGui_Text("DB test/demo:");

    ImGui_AlignTextToFramePadding();
    ImGui_Text("Browser Custom Arguments:");
    ImGui_SameLine();
    ImGui_SetNextItemWidth(690.0f);
    gui_ui_input_text(
        gui,
        "###browser_custom_arguments",
        gui->app->settings->browser_custom_arguments,
        ImGuiInputTextFlags_None);
    if(ImGui_IsItemDeactivatedAfterEdit()) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser_custom_arguments);
    }

    ImGui_AlignTextToFramePadding();
    ImGui_Text("BG interval:");
    ImGui_SameLine();
    ImGui_SetNextItemWidth(100.0f);
    ImGui_DragIntEx(
        "###bg_refresh_interval",
        &gui->app->settings->bg_refresh_interval,
        4.0,
        30,
        1440,
        "%d min",
        ImGuiSliderFlags_None);
    if(ImGui_IsItemDeactivatedAfterEdit()) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_bg_refresh_interval);
    }

    ImGui_AlignTextToFramePadding();
    ImGui_Text("Vsync:");
    ImGui_SameLine();
    if(gui_ui_checkbox(gui, "###vsync", &gui->app->settings->vsync)) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_vsync);
        // gui_window_set_vsync(gui, settings->vsync);
    }

    ImGui_AlignTextToFramePadding();
    ImGui_Text("BG on Close:");
    ImGui_SameLine();
    if(gui_ui_checkbox(gui, "###background_on_close", &gui->app->settings->background_on_close)) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_background_on_close);
    }

    ImGui_AlignTextToFramePadding();
    ImGui_Text("Accent color:");
    ImGui_SameLine();
    ImGui_SetNextItemWidth(200.0f);
    ImGui_ColorEdit3(
        "###style_accent",
        (float32_t*)&gui->app->settings->style_accent,
        ImGuiColorEditFlags_None);
    if(ImGui_IsItemDeactivatedAfterEdit()) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_style_accent);
    }

    if(ImGui_Button("Test save JSON fields")) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_default_exe_dir);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_downloads_dir);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_tags_highlights);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_manual_sort_list);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_hidden_timeline_events);
    }

    ImGui_BeginGroup();
    ImGui_AlignTextToFramePadding();
    ImGui_Text("Tabs:");
    if(ImGui_Button("Test add new tab")) {
        app_tab_create(gui->app);
    }
    for each(tab_t*, tab, tab_list_t, gui->app->tabs) {
        ImGui_PushIDInt((*tab)->id);
        bool do_delete = ImGui_Button(mdi_trash_can_outline);
        ImGui_SameLine();
        ImGui_Text("%d %d %s", (*tab)->position, (*tab)->id, m_string_get_cstr((*tab)->name));
        ImGui_PopID();
        if(do_delete) {
            tab_ptr delete_tab = *tab;
            tab_list_next(tab_it);
            if(gui->ui_state.current_tab == delete_tab) {
                gui->ui_state.current_tab = NULL;
            }
            if(gui->ui_state.dragging_tab == delete_tab) {
                gui->ui_state.dragging_tab = NULL;
            }
            app_tab_delete(gui->app, delete_tab);
        }
    }
    ImGui_EndGroup();

    ImGui_SameLine();

    ImGui_BeginGroup();
    ImGui_AlignTextToFramePadding();
    ImGui_Text("Labels:");
    if(ImGui_Button("Test add new label")) {
        app_label_create(gui->app);
    }
    for each(label_t*, label, label_list_t, gui->app->labels) {
        ImGui_PushIDInt((*label)->id);
        bool do_delete = ImGui_Button(mdi_trash_can_outline);
        ImGui_SameLine();
        ImGui_Text("%d %d %s", (*label)->position, (*label)->id, m_string_get_cstr((*label)->name));
        ImGui_PopID();
        if(do_delete) {
            label_ptr delete_label = *label;
            label_list_next(label_it);
            app_label_delete(gui->app, delete_label);
        }
    }
    ImGui_EndGroup();

    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, gui->app->games) {
        game_t* game = pair->value;
        ImGui_Text("%d %s", game->id, m_string_get_cstr(game->name));
        for each(label_ptr*, label, label_ptr_list_t, game->labels) {
            ImGui_SameLine();
            ImGui_TextUnformatted(m_string_get_cstr((*label)->name));
        }
    }
}

void gui_ui_free(gui_t* gui) {
    gui_ui_popups_free(gui);
    game_index_clear(gui->ui_state.game_index);
}
