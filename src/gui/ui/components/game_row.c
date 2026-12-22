#include "../_ui.h"

#include "_games_list.h"

void gui_ui_game_versions_format(
    game_t* game,
    bool version,
    bool finished,
    bool installed,
    m_string_ptr out) {
    m_string_reset(out);
#define ADD_VERSION(col, str)                 \
    m_string_cat_printf(                      \
        out,                                  \
        "%s%s %s",                            \
        m_string_empty_p(out) ? "" : "  |  ", \
        games_list_column[col].icon,          \
        m_string_get_cstr(str))

    const bool has_finished = !m_string_empty_p(game->finished);
    const bool has_installed = !m_string_empty_p(game->installed);
    if(version) {
        // Only the ones that differ from the latest version
        const m_string_t* current = has_installed ? &game->installed : &game->version;
        if(finished && has_finished && !m_string_equal_p(game->finished, *current)) {
            ADD_VERSION(GAMES_LIST_COLUMN_FINISHED_VERSION, game->finished);
        }
        if(installed && has_installed && !m_string_equal_p(game->installed, game->version)) {
            ADD_VERSION(GAMES_LIST_COLUMN_INSTALLED_VERSION, game->installed);
        }
        ADD_VERSION(GAMES_LIST_COLUMN_VERSION, game->version);
    } else if(has_finished && m_string_equal_p(game->finished, game->installed)) {
        // Same version, so only once
        if(finished) {
            ADD_VERSION(GAMES_LIST_COLUMN_FINISHED_VERSION, game->finished);
        } else if(installed) {
            ADD_VERSION(GAMES_LIST_COLUMN_INSTALLED_VERSION, game->installed);
        }
    } else {
        if(finished && has_finished) {
            ADD_VERSION(GAMES_LIST_COLUMN_FINISHED_VERSION, game->finished);
        }
        if(installed && has_installed) {
            ADD_VERSION(GAMES_LIST_COLUMN_INSTALLED_VERSION, game->installed);
        }
    }
#undef ADD_VERSION
}

static void gui_ui_game_name_extras(gui_t* gui, game_t* game) {
    const bool* enabled = gui->ui_state.columns_enabled;

    if(!label_ptr_list_empty_p(game->labels)) {
        ImGui_SameLine();
        gui_ui_game_labels(gui, game, false, true, true);
    }
    if(enabled[GAMES_LIST_COLUMN_STATUS_AFTER_NAME] && game->status != GAME_STATUS_NORMAL) {
        ImGui_SameLine();
        // Can also be in its own column of the same row
        ImGui_PushID("after_name");
        gui_ui_game_status(gui, game);
        ImGui_PopID();
    }

    const bool version = enabled[GAMES_LIST_COLUMN_VERSION];
    const bool finished = enabled[GAMES_LIST_COLUMN_FINISHED_VERSION];
    const bool installed = enabled[GAMES_LIST_COLUMN_INSTALLED_VERSION];
    if(version || finished || installed) {
        m_string_t versions;
        m_string_init(versions);
        gui_ui_game_versions_format(game, version, finished, installed, versions);
        ImGui_SameLine();
        ImGui_TextDisabled("%s", m_string_get_cstr(versions));
        m_string_clear(versions);
    }
}

// While games are selected, clicks are mostly for changing the selection, so the hitbox goes
// first and takes them all, and its highlights go over the widgets. Otherwise it goes last so the
// widgets still get their clicks, with the hover color under them.
static void gui_ui_game_row_hitbox(
    gui_t* gui,
    game_t* game,
    game_ptr_array_ptr shown,
    bool selecting) {
    // Columns fit their content, so going first it shouldn't make the separator column wider
    if(selecting) {
        ImGui_SameLineEx(0.0f, 0.0f);
    } else {
        ImGui_SameLine();
    }
    ImGui_SetCursorPosY(ImGui_GetCursorPosY() - gui->style->FramePadding.y);
    ImGui_PushStyleVar(ImGuiStyleVar_Alpha, gui->style->Alpha * 0.25f);
    if(selecting) {
        ImGui_PushStyleColor4(ImGuiCol_HeaderHovered, (ImColor4){});
        ImGui_PushStyleColor4(ImGuiCol_HeaderActive, (ImColor4){});
    }
    ImGui_SelectableEx(
        "###game_hitbox",
        false,
        ImGuiSelectableFlags_SpanAllColumns,
        (ImVec2){0.0f, ImGui_GetFrameHeight()});
    if(selecting) {
        ImGui_PopStyleColorEx(2);
    }
    ImGui_PopStyleVar();

    if(selecting) {
        const float32_t min_y = ImGui_GetItemRectMin().y;
        const float32_t max_y = ImGui_GetItemRectMax().y;
        if(game_selection_contains(&gui->ui_state.selection, game->id)) {
            const ImColor4 accent = gui->style->Colors[ImGuiCol_ButtonHovered];
            *gui_row_highlight_array_push_new(
                gui->ui_state.row_highlights) = (gui_row_highlight_t){
                .min_y = min_y,
                .max_y = max_y,
                .color = ImGui_GetColorU32ImVec4(gui_ui_color_alpha(gui, accent, accent.w * 0.5f)),
            };
        }
        if(ImGui_IsItemHovered(ImGuiHoveredFlags_None)) {
            const ImColor4 hover = gui->style->Colors
                                       [ImGui_IsItemActive() ? ImGuiCol_HeaderActive :
                                                               ImGuiCol_HeaderHovered];
            *gui_row_highlight_array_push_new(
                gui->ui_state.row_highlights) = (gui_row_highlight_t){
                .min_y = min_y,
                .max_y = max_y,
                .color = ImGui_GetColorU32ImVec4(gui_ui_color_alpha(gui, hover, hover.w * 0.25f)),
            };
        }
    }
    gui_ui_game_hitbox_events(gui, game, shown, true);
}

void gui_ui_game_row(gui_t* gui, game_t* game, game_ptr_array_ptr shown) {
    ImGui_PushIDInt(game->id);
    const bool selecting = game_selection_count(&gui->ui_state.selection) > 0;

    // Base row height with a buttom to align the following text calls to center vertically
    ImGui_TableSetColumnIndex(GAMES_LIST_COLUMN_SEPARATOR);
    ImGui_ButtonEx("###game_row", (ImVec2){FLT_MIN, 0});
    if(selecting) {
        gui_ui_game_row_hitbox(gui, game, shown, true);
    }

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
        case GAMES_LIST_COLUMN_PLAY_BUTTON:
            gui_ui_game_launch_button(gui, game, mdi_play);
            break;
        case GAMES_LIST_COLUMN_TYPE:
            gui_ui_game_type(gui, game, true);
            break;
        case GAMES_LIST_COLUMN_NAME:
            if(gui->app->settings->show_remove_btn) {
                gui_ui_game_remove_button(gui, game, mdi_trash_can_outline);
                ImGui_SameLine();
            }
            gui_ui_game_icons(gui, game);
            gui_ui_game_name(gui, game);
            gui_ui_game_name_extras(gui, game);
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
            gui_ui_game_finished_checkbox(gui, game, "");
            break;
        case GAMES_LIST_COLUMN_INSTALLED_CHECKBOX:
            gui_ui_game_installed_checkbox(gui, game, "");
            break;
        case GAMES_LIST_COLUMN_RATING:
            gui_ui_game_rating(gui, game);
            break;
        case GAMES_LIST_COLUMN_NOTES:
            gui_ui_game_notes(gui, game, 0.0f);
            break;
        case GAMES_LIST_COLUMN_OPEN_THREAD_BUTTON:
            gui_ui_game_open_url_button(gui, game, mdi_open_in_new);
            break;
        case GAMES_LIST_COLUMN_COPY_LINK_BUTTON:
            gui_ui_game_copy_url_button(gui, game, mdi_content_copy);
            break;
        case GAMES_LIST_COLUMN_OPEN_FOLDER_BUTTON:
            gui_ui_game_open_folder_button(gui, game, mdi_folder_open_outline);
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

    if(!selecting) {
        gui_ui_game_row_hitbox(gui, game, shown, false);
    } else {
        // Takes the same space the hitbox does when it goes last, so columns stay where they are
        ImGui_SameLine();
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
    }

    ImGui_PopID();
}
