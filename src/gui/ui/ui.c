#include "ui.h"

#include "_ui.h"

#include <dcimgui/dcimgui_internal.h>
#include <plat/_plat_app.h>

void gui_ui_init(gui_t* gui) {
    gui->ui_state.current_tab = NULL;
    gui->ui_state.dragging_tab = NULL;
    game_index_init(gui->ui_state.game_index);
    gui->ui_state.need_game_index_rebuild = true;
    gui->ui_state.game_index_generation = gui->app->games_generation;
    gui->ui_state.is_filtering = false;
    gui->ui_state.ghost_columns_enabled_count = 0;
    gui->ui_state.prev_manual_sort = false;
    game_selection_init(&gui->ui_state.selection);
    gui_row_highlight_array_init(gui->ui_state.row_highlights);
    gui->ui_state.file_picker = NULL;
    gui->ui_state.refresh_results_generation = gui->app->refresh.results_generation;
    gui->ui_state.refresh_updates_generation = gui->app->refresh.updates_generation;
    gui->ui_state.captcha_prompt = 0;
    gui->ui_state.notifs_generation = gui->app->refresh.notifs_generation;
    gui->ui_state.refresh_ratio_smooth = 0.0f;
    gui->ui_state.zoom_area_wheel = 0.0f;
    gui->ui_state.refresh_bar_shown = false;
    gui->ui_state.scroll_percent = 0.0f;
    gui->ui_state.switched_display_mode = false;
    m_string_init(gui->ui_state.add_box_text);
    m_string_init(gui->ui_state.status_text);
    m_string_init(gui->ui_state.settings_search);
    m_string_init(gui->ui_state.icon_search);
    m_string_init(gui->ui_state.tag_search);
    gui->ui_state.add_box_valid = false;
    gui->ui_state.game_hitbox_click = false;
    gui->ui_state.hovered_game = 0;
    gui->ui_state.previews_dragging = false;
    gui->ui_state.previews_grabbing_scrollbar = false;
    gui->ui_state.previews_resizing = false;
    gui->ui_state.viewer_index = 0;
    gui->ui_state.viewer_zoom = 1.0f;
    gui->ui_state.viewer_open = false;
    gui->ui_state.popup_keep_weak = false;
    gui->ui_state.default_style = *gui->style;
#ifdef NDEBUG
    // Programmer errors are for us, users can't do anything about them
    gui->io->ConfigDebugHighlightIdConflicts = false;
    gui->io->ConfigErrorRecoveryEnableTooltip = false;
#endif
    gui_ui_popups_init(gui);
}

float32_t gui_ui_size(gui_t* gui, float32_t size) {
    return size * gui->app->settings->interface_scaling;
}

int32_t gui_ui_percent(int64_t progress, int64_t total) {
    if(total <= 0) return 0;
    if(progress >= total) return 100;
    return MIN((int32_t)llround((float64_t)progress * 100.0 / (float64_t)total), 99);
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

static void gui_ui_backspace(m_string_ptr text) {
    size_t size = m_string_size(text);
    while(size > 0 && (m_string_get_char(text, size - 1) & 0xC0) == 0x80) {
        size--;
    }
    if(size > 0) {
        size--;
    }
    m_string_left(text, size);
}

bool gui_ui_capture_typing(gui_t* gui, m_string_ptr text) {
    bool changed = false;

    // SDL only sends characters while text input is on, which Dear ImGui does for active fields
    ImGuiPlatformImeData* ime_data = &ImGui_GetCurrentContext()->PlatformImeData;
    ime_data->WantTextInput = true;
    ime_data->ViewportId = ImGui_GetMainViewport()->ID;

    if(ImGui_IsKeyPressed(ImGuiKey_Backspace) && !m_string_empty_p(text)) {
        gui_ui_backspace(text);
        changed = true;
    }
    const ImVector_ImWchar* chars = &gui->io->InputQueueCharacters;
    if(chars->Size > 0) {
        // The box only gets focused next frame, so the characters are typed again then
        for(int32_t i = 0; i < chars->Size; i++) {
            ImGuiIO_AddInputCharacter(gui->io, chars->Data[i]);
        }
        ImGui_SetKeyboardFocusHere();
    }
    return changed;
}

void gui_ui_drop(gui_t* gui, const char* path) {
    PLAT_LOG_D(PFX, "Dropped '%s'", path);
    if(gui_ui_file_picker_drop(gui, path)) return;
    const char* extension = strrchr(path, '.');
    if(extension == NULL || strchr(extension, '/') != NULL) return;
    if(SDL_strcasecmp(extension, ".html") == 0) {
        app_import_bookmarks(gui->app, path);
    } else if(SDL_strcasecmp(extension, ".url") == 0) {
        app_import_url_shortcut(gui->app, path);
    }
}

game_ptr_array_t* gui_ui_shown_games(gui_t* gui) {
    return game_index_get(
        gui->ui_state.game_index,
        gui->ui_state.current_tab == NULL ? TAB_ID_NULL : gui->ui_state.current_tab->id);
}

bool gui_ui_is_topmost(gui_t* gui) {
    UNUSED(gui);

    return !ImGui_IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
}

void gui_ui_escape_closes_popup(gui_t* gui) {
    UNUSED(gui);
    const ImVector_ImGuiPopupData* popups = &ImGui_GetCurrentContext()->OpenPopupStack;
    // An active item like a text field takes it first, to stop editing
    if(popups->Size == 0 || ImGui_IsAnyItemActive() ||
       !ImGui_IsKeyPressedEx(ImGuiKey_Escape, false)) {
        return;
    }
    const ImGuiWindow* window = popups->Data[popups->Size - 1].Window;
    if(window == NULL || (window->Flags & ImGuiWindowFlags_Modal)) return;
    ImGui_ClosePopupToLevel(popups->Size - 1, true);
    ImGui_SetKeyOwner(
        ImGuiKey_Escape,
        ImGui_GetID("###escape_closes_popup"),
        ImGuiInputFlags_LockThisFrame);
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

    gui->io->ConfigDragClickToInputText = true;
    gui->io->ConfigScrollbarScrollByPage = false;

    gui->style->ItemSpacing.x = gui->style->ItemSpacing.y;
    gui->style->ScrollbarSize = 10.0f;
    gui->style->ScrollbarPadding = 3.0f;
    gui->style->FrameBorderSize = 1.2f;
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
        gui->style->Colors[ImGuiCol_CheckboxSelectedBg] =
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
    const float32_t sidebar_width = gui_ui_size(gui, 250.0f) + gui->style->IndentSpacing * 0.5f;
    gui_ui_escape_closes_popup(gui);

    // Main pane

    ImGui_BeginChild(
        "###main_frame",
        (ImVec2){-sidebar_width, 0.0f},
        ImGuiChildFlags_None,
        ImGuiWindowFlags_None);
    gui->ui_state.hovered_game = 0;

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

    // Status text, sized before the sidebar so it can leave room for it
    // TODO: drop " beta" and add " by WillyJL" in release builds, like Python
    const char* status_text = "F95Checker " PLAT_APP_VERSION " beta";
    const bool busy = app_status_text(gui->app, gui->ui_state.status_text);
    if(busy) {
        status_text = m_string_get_cstr(gui->ui_state.status_text);
    }
    const float32_t _3 = gui_ui_size(gui, 3.0f);
    const float32_t _6 = gui_ui_size(gui, 6.0f);
    const ImVec2 text_size = ImGui_CalcTextSize(status_text);
    const ImVec2 window_pos = ImGui_GetWindowPos();
    const ImVec2 window_size = ImGui_GetWindowSize();
    const float32_t text_x = window_pos.x + window_size.x - text_size.x - _6;
    const float32_t text_y = window_pos.y + window_size.y - text_size.y - _6;

    ImGui_SameLineEx(0.0f, gui->style->ItemSpacing.x);

    // Sidebar

    ImGui_BeginChild(
        "###sidebar_frame",
        (ImVec2){sidebar_width - gui->style->ItemSpacing.x + 1.0f, -text_size.y},
        ImGuiChildFlags_None,
        ImGuiWindowFlags_None);

    gui_ui_side_bar(gui);

    ImGui_EndChild();

    ImGui_SetCursorScreenPos((ImVec2){text_x - _3, text_y});
    if(ImGui_InvisibleButton("###status_text", (ImVec2){text_size.x + _6, text_size.y + _3}, 0)) {
        gui_ui_about_open(gui);
    } else if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        app_open_webpage(gui->app, "https://" F95ZONE_DOMAIN);
    }
    ImGui_SetCursorScreenPos((ImVec2){text_x, text_y});
    ImGui_TextUnformatted(status_text);
    if(busy) {
        const float32_t radius = text_size.y * 0.4f;
        gui_ui_spinner(
            gui,
            (ImVec2){text_x - _6 - radius, text_y + text_size.y / 2.0f},
            radius,
            ImGui_GetColorU32(ImGuiCol_ButtonHovered));
    }

    gui_ui_game_exes_missing(gui);
    gui_ui_popups(gui);
}

void gui_ui_tick(gui_t* gui) {
    gui_ui_refresh_results(gui);
    gui_ui_f95zone(gui);
    gui_ui_rpdl(gui);
    msgbox_t* msgbox;
    while((msgbox = app_msgbox_pop(gui->app)) != NULL) {
        gui_ui_msgbox_push(gui, msgbox, NULL, 0, NULL, NULL);
    }
    gui_ui_games_imports(gui);
}

void gui_ui_free(gui_t* gui) {
    gui_ui_popups_free(gui);
    game_index_clear(gui->ui_state.game_index);
    game_selection_clear(&gui->ui_state.selection);
    gui_row_highlight_array_clear(gui->ui_state.row_highlights);
    m_string_clear(gui->ui_state.add_box_text);
    m_string_clear(gui->ui_state.status_text);
    m_string_clear(gui->ui_state.settings_search);
    m_string_clear(gui->ui_state.icon_search);
    m_string_clear(gui->ui_state.tag_search);
}
