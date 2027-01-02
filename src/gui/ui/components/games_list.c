#include "../_ui.h"

#include "_games_list.h"

#include "../../ini.h"

#include <dcimgui/dcimgui_internal.h>

static const ImGuiTableColumnFlags
    games_list_ghost_column_flags = ImGuiTableColumnFlags_NoHeaderWidth |
                                    ImGuiTableColumnFlags_NoReorder |
                                    ImGuiTableColumnFlags_NoResize | ImGuiTableColumnFlags_NoSort;

// Saved settings find columns by ids hashed from the label after ###, which is the Python
// version's label so the shown one can change
const games_list_column_info_t games_list_column[] = {
    [GAMES_LIST_COLUMN_MANUAL_SORT] =
        {
            .icon = mdi_cursor_move,
            .label = mdi_cursor_move " Manual Sort###\U000F01BE Manual Sort",
            .header = "##Manual Sort",
            .flags = games_list_ghost_column_flags | ImGuiTableColumnFlags_DefaultHide,
            .ghost = true,
        },
    [GAMES_LIST_COLUMN_VERSION] =
        {
            .icon = mdi_star_shooting,
            .label = mdi_star_shooting " Version###\U000F1741 Version",
            .header = "##Version",
            .flags = games_list_ghost_column_flags,
            .ghost = true,
        },
    [GAMES_LIST_COLUMN_FINISHED_VERSION] =
        {
            .icon = mdi_flag_checkered,
            .label = mdi_flag_checkered " Finished Version###\U000F023C Finished Version",
            .header = "##Finished Version",
            .flags = games_list_ghost_column_flags | ImGuiTableColumnFlags_DefaultHide,
            .ghost = true,
        },
    [GAMES_LIST_COLUMN_INSTALLED_VERSION] =
        {
            .icon = mdi_download,
            .label = mdi_download " Installed Version###\U000F01DA Installed Version",
            .header = "##Installed Version",
            .flags = games_list_ghost_column_flags | ImGuiTableColumnFlags_DefaultHide,
            .ghost = true,
        },
    [GAMES_LIST_COLUMN_STATUS_AFTER_NAME] =
        {
            .icon = mdi_checkbox_marked_circle,
            .label = mdi_checkbox_marked_circle
            " Status (after name)###\U000F0133 Status (after name)",
            .header = "##Status (after name)",
            .flags = games_list_ghost_column_flags,
            .ghost = true,
        },
    [GAMES_LIST_COLUMN_SEPARATOR] =
        {
            .icon = "",
            .label = "-----------------------------------###-----------------------------------",
            .header = "##---------------------------------",
            .flags = games_list_ghost_column_flags | ImGuiTableColumnFlags_NoHide,
            .ghost = true,
        },
    [GAMES_LIST_COLUMN_PLAY_BUTTON] =
        {
            .icon = mdi_play,
            .label = mdi_play " Play Button###\U000F040A Play Button",
            .header = "##Play Button",
            .flags = ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_NoResize,
        },
    [GAMES_LIST_COLUMN_TYPE] =
        {
            .icon = mdi_book_information_variant,
            .label = mdi_book_information_variant " Type###\U000F106F Type",
            .header = "Type",
            .flags = ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_TYPE,
        },
    [GAMES_LIST_COLUMN_NAME] =
        {
            .icon = mdi_gamepad_variant,
            .label = mdi_gamepad_variant " Name###\U000F0297 Name",
            .header = "Name",
            .flags = ImGuiTableColumnFlags_NoHide | ImGuiTableColumnFlags_WidthStretch |
                     ImGuiTableColumnFlags_DefaultSort,
            .sort_key = GAME_SORT_KEY_NAME,
        },
    [GAMES_LIST_COLUMN_DEVELOPER] =
        {
            .icon = mdi_account,
            .label = mdi_account " Developer###\U000F0004 Developer",
            .header = "Developer",
            .flags = ImGuiTableColumnFlags_DefaultHide | ImGuiTableColumnFlags_WidthStretch,
            .sort_key = GAME_SORT_KEY_DEVELOPER,
        },
    [GAMES_LIST_COLUMN_LAST_UPDATED] =
        {
            .icon = mdi_update,
            .label = mdi_update " Last Updated###\U000F06B0 Last Updated",
            .header = "Last Updated",
            .flags = ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_LAST_UPDATED,
        },
    [GAMES_LIST_COLUMN_LAST_LAUNCHED] =
        {
            .icon = mdi_play,
            .label = mdi_play " Last Launched###\U000F040A Last Launched",
            .header = "Last Launched",
            .flags = ImGuiTableColumnFlags_DefaultHide |
                     ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_LAST_LAUNCHED,
        },
    [GAMES_LIST_COLUMN_ADDED_ON] =
        {
            .icon = mdi_plus,
            .label = mdi_plus " Added On###\U000F0415 Added On",
            .header = "Added On",
            .flags = ImGuiTableColumnFlags_DefaultHide |
                     ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_ADDED_ON,
        },
    [GAMES_LIST_COLUMN_FINISHED_CHECKBOX] =
        {
            .icon = mdi_flag_checkered,
            .label = mdi_flag_checkered " Finished###\U000F023C Finished",
            .header = mdi_flag_checkered,
            .flags = ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_FINISHED,
        },
    [GAMES_LIST_COLUMN_INSTALLED_CHECKBOX] =
        {
            .icon = mdi_download,
            .label = mdi_download " Installed###\U000F01DA Installed",
            .header = mdi_download,
            .flags = ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_INSTALLED,
        },
    [GAMES_LIST_COLUMN_RATING] =
        {
            .icon = mdi_star,
            .label = mdi_star " Rating###\U000F04CE Rating",
            .header = "Rating",
            .flags = ImGuiTableColumnFlags_DefaultHide |
                     ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_RATING,
        },
    [GAMES_LIST_COLUMN_NOTES] =
        {
            .icon = mdi_draw_pen,
            .label = mdi_draw_pen " Notes###\U000F19B9 Notes",
            .header = "Notes",
            .flags = ImGuiTableColumnFlags_DefaultHide | ImGuiTableColumnFlags_WidthStretch,
            .sort_key = GAME_SORT_KEY_NOTES,
        },
    [GAMES_LIST_COLUMN_OPEN_THREAD_BUTTON] =
        {
            .icon = mdi_open_in_new,
            .label = mdi_open_in_new " Open Thread###\U000F03CC Open Thread",
            .header = "##Open Thread",
            .flags = ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_NoResize,
        },
    [GAMES_LIST_COLUMN_COPY_LINK_BUTTON] =
        {
            .icon = mdi_content_copy,
            .label = mdi_content_copy " Copy Link###\U000F018F Copy Link",
            .header = "##Copy Link",
            .flags = ImGuiTableColumnFlags_DefaultHide | ImGuiTableColumnFlags_NoSort |
                     ImGuiTableColumnFlags_NoResize,
        },
    [GAMES_LIST_COLUMN_OPEN_FOLDER_BUTTON] =
        {
            .icon = mdi_folder_open_outline,
            .label = mdi_folder_open_outline " Open Folder###\U000F0DCF Open Folder",
            .header = "##Open Folder",
            .flags = ImGuiTableColumnFlags_DefaultHide | ImGuiTableColumnFlags_NoSort |
                     ImGuiTableColumnFlags_NoResize,
        },
    [GAMES_LIST_COLUMN_STATUS_OWN_COLUMN] =
        {
            .icon = mdi_checkbox_marked_circle,
            .label = mdi_checkbox_marked_circle
            " Status (own column)###\U000F0133 Status (own column)",
            .header = "##Status (own column)",
            .flags = ImGuiTableColumnFlags_DefaultHide | ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_STATUS,
        },
    [GAMES_LIST_COLUMN_SCORE] =
        {
            .icon = mdi_message_star,
            .label = mdi_message_star " Forum Score###\U000F069A Forum Score",
            .header = mdi_message_star,
            .flags = ImGuiTableColumnFlags_DefaultHide |
                     ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_SCORE,
        },
    [GAMES_LIST_COLUMN_PLAYTIME] =
        {
            .icon = mdi_timer_play_outline,
            .label = mdi_timer_play_outline " Playtime###\U000F1AE1 Playtime",
            .header = mdi_timer_play_outline,
            .flags = ImGuiTableColumnFlags_DefaultHide |
                     ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_NoResize,
            .sort_key = GAME_SORT_KEY_PLAYTIME,
        },
};

const char* const games_list_python_column_labels[] = {
    "\U000F01BE Manual Sort",
    "\U000F1741 Version",
    "\U000F023C Finished Version",
    "\U000F01DA Installed Version",
    "\U000F0133 Status (after name)",
    "-----------------------------------",
    "\U000F040A Play Button",
    "\U000F106F Type",
    "\U000F0297 Name",
    "\U000F0004 Developer",
    "\U000F06B0 Last Updated",
    "\U000F040A Last Launched",
    "\U000F0415 Added On",
    "\U000F023C Finished",
    "\U000F01DA Installed",
    "\U000F04CE Rating",
    "\U000F19B9 Notes",
    "\U000F03CC Open Thread",
    "\U000F018F Copy Link",
    "\U000F0DCF Open Folder",
    "\U000F0133 Status (own column)",
    "\U000F069A Forum Score",
    "\U000F1AE1 Playtime",
};
const char* games_list_column_name(games_list_column_t col, int32_t* len) {
    const games_list_column_info_t* column = &games_list_column[col];
    // Labels are the icon, a space and the name
    const char* name = column->label + strlen(column->icon) + (column->icon[0] != '\0' ? 1 : 0);
    const char* id = strstr(name, "###");
    *len = (int32_t)(id != NULL ? (size_t)(id - name) : strlen(name));
    return name;
}

const size_t games_list_python_column_labels_count = ARRAY_LEN(games_list_python_column_labels);

bool games_list_import_python_settings(ImGuiID python_id, ImGuiID id) {
    if(ImGui_TableSettingsFindByID(id) != NULL) return false;
    const ImGuiTableSettings* python = ImGui_TableSettingsFindByID(python_id);
    if(python == NULL ||
       python->ColumnsCount != (ImGuiTableColumnIdx)games_list_python_column_labels_count) {
        return false;
    }

    // Creating settings can move the others
    const ImGuiTableSettings header = *python;
    ImGuiTableColumnSettings columns[ARRAY_LEN(games_list_python_column_labels)];
    memcpy(
        columns,
        ImGuiTableSettings_GetColumnSettings((ImGuiTableSettings*)python),
        sizeof(columns));

    ImGuiTableSettings* settings = ImGui_TableSettingsCreate(id, header.ColumnsCount);
    settings->SaveFlags = header.SaveFlags;
    settings->RefScale = header.RefScale;
    ImGuiTableColumnSettings* settings_columns = ImGuiTableSettings_GetColumnSettings(settings);
    for(size_t i = 0; i < games_list_python_column_labels_count; i++) {
        settings_columns[i] = columns[i];
        settings_columns[i].ID = ImHashStr(games_list_python_column_labels[i]);
    }
    ImGui_MarkIniSettingsDirty();
    PLAT_LOG_I(
        PFX,
        "Imported game list columns from the Python version (0x%08X -> 0x%08X)",
        python_id,
        id);
    return true;
}

static void gui_ui_games_list_tick_index(gui_t* gui, ImGuiTableSortSpecs* sort_specs) {
    const bool is_manual_sort = gui->ui_state.columns_enabled[GAMES_LIST_COLUMN_MANUAL_SORT];
    if(gui->ui_state.prev_manual_sort != is_manual_sort) {
        gui->ui_state.prev_manual_sort = is_manual_sort;
        PLAT_LOG_T(PFX, "Manual sort %s", is_manual_sort ? "enabled" : "disabled");
        gui->ui_state.need_game_index_rebuild = true;
    }

    if(gui->ui_state.game_index_generation != gui->app->games_generation) {
        gui->ui_state.game_index_generation = gui->app->games_generation;
        gui->ui_state.need_game_index_rebuild = true;
    }

    // FIXME: check if filters changed and mark for game index rebuild

    if(sort_specs->SpecsDirty) {
        sort_specs->SpecsDirty = false;
        gui->ui_state.need_game_index_rebuild = true;
    }

    if(gui->ui_state.need_game_index_rebuild) {
        gui->ui_state.need_game_index_rebuild = false;
        game_sort_spec_t game_sort_specs[_GAMES_LIST_COLUMN_MAX];
        size_t game_sort_specs_count = 0;
        for(int32_t i = 0; i < sort_specs->SpecsCount; i++) {
            const ImGuiTableColumnSortSpecs* sort_spec = &sort_specs->Specs[i];
            plat_assert(sort_spec->ColumnIndex < _GAMES_LIST_COLUMN_MAX);
            game_sort_key_t key = games_list_column[sort_spec->ColumnIndex].sort_key;
            if(key == GAME_SORT_KEY_SCORE && gui->app->settings->weighted_score) {
                key = GAME_SORT_KEY_SCORE_WEIGHTED;
            }
            game_sort_specs[game_sort_specs_count++] = (game_sort_spec_t){
                .key = key,
                .ascending = sort_spec->SortDirection == ImGuiSortDirection_Ascending,
            };
        }
        const bool manual_sort_list_changed = game_index_rebuild(
            gui->ui_state.game_index,
            game_sort_specs,
            game_sort_specs_count,
            gui->app->games,
            gui->app->tabs,
            is_manual_sort ? gui->app->settings->manual_sort_list : NULL);
        if(manual_sort_list_changed) {
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_manual_sort_list);
        }

        game_ptr_array_t* shown = game_index_get(
            gui->ui_state.game_index,
            gui->ui_state.current_tab == NULL ? TAB_ID_NULL : gui->ui_state.current_tab->id);
        if(shown != NULL) {
            game_selection_prune(&gui->ui_state.selection, *shown);
        }
    }
}

static bool gui_ui_games_list_begin(
    gui_t* gui,
    bool draw_header,
    bool can_reorder,
    float32_t height) {
    m_string_t table_id;
    if(gui->app->settings->independent_tab_views) {
        m_string_init_printf(
            table_id,
            "###game_list%d",
            gui->ui_state.current_tab == NULL ? TAB_ID_NULL : gui->ui_state.current_tab->id);
    } else {
        m_string_init_set(table_id, "###game_list");
    }

    // HACK: custom toggles in table header right click menu by adding tiny empty "ghost" columns
    // and hiding them by starting the table render before the content region.
    float32_t ghost_column_size = gui->style->FramePadding.x + gui->style->CellPadding.x * 2;
    float32_t table_offset = ghost_column_size * gui->ui_state.ghost_columns_enabled_count;
    ImGui_SetCursorPosX(ImGui_GetCursorPosX() - table_offset);

    const ImGuiID id = ImGui_GetID(m_string_get_cstr(table_id));
    if(ImGui_TableFindByID(id) == NULL) {
        games_list_import_python_settings(
            gui_ini_python_main_frame_id(m_string_get_cstr(table_id)),
            id);
    }
    bool ret = ImGui_BeginTableEx(
        m_string_get_cstr(table_id),
        _GAMES_LIST_COLUMN_MAX,
        ImGuiTableFlags_Hideable | ImGuiTableFlags_NoBordersInBodyUntilResize |
            ImGuiTableFlags_NoHostExtendY | ImGuiTableFlags_Reorderable |
            ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
            ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortMulti,
        (ImVec2){0, height},
        0);
    if(ret) {
        // Setup columns
        uint8_t ghost_columns_enabled_count = 0;
        ImGuiTableColumnFlags extra_flags = can_reorder ? ImGuiTableColumnFlags_None :
                                                          ImGuiTableColumnFlags_NoReorder;
        for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
            const games_list_column_info_t* column = &games_list_column[col];
            ImGui_TableSetupColumn(column->label, column->flags | extra_flags);
            const bool is_enabled = ImGui_TableGetColumnFlags(col) &
                                    ImGuiTableColumnFlags_IsEnabled;
            gui->ui_state.columns_enabled[col] = is_enabled;
            if(is_enabled && column->ghost) {
                ghost_columns_enabled_count += 1;
                if(col == GAMES_LIST_COLUMN_MANUAL_SORT) {
                    // Manual sorting enabled, disable sorting for all other columns
                    extra_flags |= ImGuiTableColumnFlags_NoSort;
                }
            }
        }
        gui->ui_state.ghost_columns_enabled_count = ghost_columns_enabled_count;

        // Column headers
        if(draw_header) {
            ImGui_TableSetupScrollFreeze(0, 1);
            ImGui_TableNextRowEx(ImGuiTableRowFlags_Headers, 0);
            for(games_list_column_t col = 0; col < _GAMES_LIST_COLUMN_MAX; col++) {
                ImGui_TableSetColumnIndex(col);
                ImGui_TableHeader(games_list_column[col].header);
            }
        }

        // Rebuild game index if necessary
        gui_ui_games_list_tick_index(gui, ImGui_TableGetSortSpecs());
    }

    m_string_clear(table_id);
    return ret;
}

void gui_ui_games_list(gui_t* gui) {
    const float32_t bottom_bar_height = ImGui_GetFrameHeightWithSpacing();
    if(gui_ui_games_list_begin(gui, true, true, -bottom_bar_height)) {
        gui_ui_games_sync_scroll(gui);

        // Just rebuilt, missing only if the tab bar didn't run after the shown tab closed
        game_ptr_array_t* shown = gui_ui_shown_games(gui);
        game_ptr_array_ptr game_array = shown != NULL ? *shown : NULL;
        const size_t games_count = game_array != NULL ? game_ptr_array_size(game_array) : 0;

        gui_row_highlight_array_reset(gui->ui_state.row_highlights);
        ImGuiListClipper clipper = {0};
        ImGuiListClipper_Begin(&clipper, games_count, ImGui_GetFrameHeightWithSpacing());

        while(ImGuiListClipper_Step(&clipper)) {
            for(int32_t clip_i = clipper.DisplayStart;
                clip_i < clipper.DisplayEnd && clip_i < (int32_t)games_count;
                clip_i++) {
                ImGui_TableNextRow();
                gui_ui_game_row(gui, *game_ptr_array_get(game_array, clip_i), game_array);
            }
        }

        // Tables draw columns in separate channels and merge them when ending, only after that
        // can something go over all of them. Clipped below the header like the rows.
        const ImRect clip = ImGui_GetCurrentTable()->Bg2ClipRectForDrawCmd;
        ImDrawList* draw_list = ImGui_GetWindowDrawList();
        ImGui_EndTable();
        ImDrawList_PushClipRect(draw_list, clip.Min, clip.Max, false);
        for each(
            gui_row_highlight_t*,
            highlight,
            gui_row_highlight_array_t,
            gui->ui_state.row_highlights) {
            ImDrawList_AddRectFilled(
                draw_list,
                (ImVec2){clip.Min.x, highlight->min_y},
                (ImVec2){clip.Max.x, highlight->max_y},
                highlight->color);
        }
        ImDrawList_PopClipRect(draw_list);
    }
}

void gui_ui_games_sync_scroll(gui_t* gui) {
    // Waits for the new view to have something to scroll, like Python
    const float32_t scroll_max = ImGui_GetScrollMaxY();
    if(scroll_max <= 1.0f) return;
    if(gui->ui_state.switched_display_mode) {
        ImGui_SetScrollY(gui->ui_state.scroll_percent * scroll_max);
        gui->ui_state.switched_display_mode = false;
    } else {
        gui->ui_state.scroll_percent = ImGui_GetScrollY() / scroll_max;
    }
}

void gui_ui_games_list_tick_columns(gui_t* gui, bool draw_header) {
    // HACK: get sort and column specs for list mode in grid and kanban mode
    const float32_t prev_pos_y = ImGui_GetCursorPosY();
    const float32_t header_height = draw_header ? ImGui_GetTextLineHeightWithSpacing() : -FLT_MIN;
    if(gui_ui_games_list_begin(gui, draw_header, false, header_height)) {
        ImGui_EndTable();
    }
    if(!draw_header) {
        ImGui_SetCursorPosY(prev_pos_y);
    }
}
