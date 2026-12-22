#include "../_ui.h"

#include "_games_list.h"

static const games_list_column_t gui_ui_game_cell_buttons[] = {
    GAMES_LIST_COLUMN_PLAY_BUTTON,
    GAMES_LIST_COLUMN_OPEN_FOLDER_BUTTON,
    GAMES_LIST_COLUMN_OPEN_THREAD_BUTTON,
    GAMES_LIST_COLUMN_COPY_LINK_BUTTON,
};
static const char* const gui_ui_game_cell_button_names[] = {
    " Play",
    " Folder",
    " Thread",
    " Link",
};
static const games_list_column_t gui_ui_game_cell_checkboxes[] = {
    GAMES_LIST_COLUMN_FINISHED_CHECKBOX,
    GAMES_LIST_COLUMN_INSTALLED_CHECKBOX,
};

void gui_ui_game_cell_config(gui_t* gui, gui_game_cell_config_t* config) {
    const ImGuiStyle* style = gui->style;
    const bool* enabled = gui->ui_state.columns_enabled;

    m_string_t icons;
    m_string_t names;
    m_string_init(icons);
    m_string_init(names);
    uint8_t buttons = 0;
    for(size_t i = 0; i < ARRAY_LEN(gui_ui_game_cell_buttons); i++) {
        if(!enabled[gui_ui_game_cell_buttons[i]]) continue;
        buttons++;
        m_string_cat_cstr(icons, games_list_column[gui_ui_game_cell_buttons[i]].icon);
        m_string_cat_cstr(names, gui_ui_game_cell_button_names[i]);
    }
    uint8_t checkboxes = 0;
    for(size_t i = 0; i < ARRAY_LEN(gui_ui_game_cell_checkboxes); i++) {
        if(!enabled[gui_ui_game_cell_checkboxes[i]]) continue;
        checkboxes++;
        m_string_cat_cstr(icons, games_list_column[gui_ui_game_cell_checkboxes[i]].icon);
    }

    config->side_indent = style->ItemSpacing.x * 2;
    config->action_items = buttons + checkboxes;
    config->cluster_pad = style->ItemSpacing.x * 3;
    config->bg_color = ImGui_GetColorU32ImVec4(style->Colors[ImGuiCol_TableRowBgAlt]);
    config->frame_height = ImGui_GetFrameHeight();

    const float32_t actions_width = style->ItemSpacing.x * config->action_items +
                                    style->FramePadding.x * 2 * buttons +
                                    style->ItemInnerSpacing.x * checkboxes +
                                    config->frame_height * checkboxes +
                                    ImGui_CalcTextSize(m_string_get_cstr(icons)).x;
    m_string_printf(icons, "%s00/00/0000", games_list_column[GAMES_LIST_COLUMN_LAST_UPDATED].icon);
    // Type and version line, or the clustered data
    const float32_t base_width = MAX(
        2 * gui_ui_game_type_width(gui),
        style->ItemSpacing.x + ImGui_CalcTextSize(m_string_get_cstr(icons)).x);
    config->min_width = config->side_indent * 2 + MAX(actions_width, base_width);
    config->min_expand_width = config->side_indent * 2 +
                               MAX(actions_width + ImGui_CalcTextSize(m_string_get_cstr(names)).x,
                                   base_width);

    m_string_clear(icons);
    m_string_clear(names);
}

// TODO: draw the cover image once images are loaded, cropped to the ratio and fit like Python
static bool gui_ui_game_cell_image(float32_t width, float32_t height, float32_t rounding) {
    const ImVec2 size = {width, height};
    const bool visible = ImGui_IsRectVisibleBySize(size);
    if(visible) {
        const ImVec2 min = ImGui_GetCursorScreenPos();
        ImDrawList_AddRectFilledEx(
            ImGui_GetWindowDrawList(),
            min,
            (ImVec2){min.x + width, min.y + height},
            ImGui_GetColorU32(ImGuiCol_FrameBg),
            rounding,
            ImDrawFlags_RoundCornersTop);
        const ImVec2 icon_size = ImGui_CalcTextSize(mdi_image_outline);
        const ImVec2 pos = ImGui_GetCursorPos();
        ImGui_SetCursorPos(
            (ImVec2){pos.x + (width - icon_size.x) / 2, pos.y + (height - icon_size.y) / 2});
        ImGui_TextDisabled(mdi_image_outline);
        ImGui_SetCursorPos(pos);
    }
    ImGui_Dummy(size);
    return visible;
}

// Longest start of the version that fits half the cell, by whole characters
static size_t gui_ui_game_cell_version_cut(const char* version, size_t size, float32_t max_width) {
    while(size > 0 && ImGui_CalcTextSizeEx(version, version + size, false, -1.0f).x > max_width) {
        size--;
        while(size > 0 && ((uint8_t)version[size] & 0xC0) == 0x80) {
            size--;
        }
    }
    return size;
}

static void gui_ui_game_cell_overlays(
    gui_t* gui,
    game_t* game,
    ImVec2 pos,
    float32_t width,
    float32_t image_height,
    const gui_game_cell_config_t* config) {
    const ImGuiStyle* style = gui->style;
    const ImVec2 prev_pos = ImGui_GetCursorPos();
    const float32_t bottom_y = pos.y + image_height + style->ItemSpacing.y -
                               config->frame_height / 2;

    if(gui->app->settings->show_remove_btn) {
        ImGui_SetCursorPos((ImVec2){pos.x + style->ItemSpacing.x, pos.y + style->ItemSpacing.y});
        gui_ui_game_remove_button(gui, game, mdi_trash_can_outline);
    }
    if(gui->ui_state.columns_enabled[GAMES_LIST_COLUMN_TYPE]) {
        ImGui_SetCursorPos((ImVec2){pos.x + style->ItemSpacing.x, bottom_y});
        gui_ui_game_type(gui, game, false);
    }
    if(gui->ui_state.columns_enabled[GAMES_LIST_COLUMN_VERSION]) {
        const char* version = m_string_get_cstr(game->version);
        const size_t size = m_string_size(game->version);
        const size_t cut = gui_ui_game_cell_version_cut(version, size, width / 2);
        m_string_t text;
        m_string_init(text);
        m_string_set_cstrn(text, version, cut);
        const float32_t text_width = ImGui_CalcTextSize(m_string_get_cstr(text)).x;
        ImGui_SetCursorPos((ImVec2){
            pos.x + width - config->side_indent - style->ItemSpacing.x - text_width,
            bottom_y,
        });
        gui_ui_framed_text_begin(gui, (ImColor4){0.3f, 0.3f, 0.3f, 1.0f}, true);
        // Can be the same text as the type, like Unchecked
        ImGui_PushID("version");
        ImGui_SmallButton(m_string_get_cstr(text));
        ImGui_PopID();
        if(cut != size) {
            ImGui_SetItemTooltip("%s", version);
        }
        gui_ui_framed_text_end(gui, true);
        m_string_clear(text);
    }

    ImGui_SetCursorPos(prev_pos);
}

static void gui_ui_game_cell_actions(
    gui_t* gui,
    game_t* game,
    float32_t width,
    bool expand,
    const gui_game_cell_config_t* config) {
    if(!ImGui_IsRectVisibleBySize((ImVec2){width, config->frame_height})) {
        ImGui_Dummy((ImVec2){0.0f, config->frame_height});
        return;
    }
    const bool* enabled = gui->ui_state.columns_enabled;
    m_string_t label;
    m_string_init(label);
    bool first = true;
    for(size_t i = 0; i < ARRAY_LEN(gui_ui_game_cell_buttons); i++) {
        const games_list_column_t col = gui_ui_game_cell_buttons[i];
        if(!enabled[col]) continue;
        if(!first) {
            ImGui_SameLine();
        }
        first = false;
        m_string_printf(
            label,
            "%s%s",
            games_list_column[col].icon,
            expand ? gui_ui_game_cell_button_names[i] : "");
        switch(col) {
        case GAMES_LIST_COLUMN_PLAY_BUTTON:
            gui_ui_game_launch_button(gui, game, m_string_get_cstr(label));
            break;
        case GAMES_LIST_COLUMN_OPEN_FOLDER_BUTTON:
            gui_ui_game_open_folder_button(gui, game, m_string_get_cstr(label));
            break;
        case GAMES_LIST_COLUMN_OPEN_THREAD_BUTTON:
            gui_ui_game_open_url_button(gui, game, m_string_get_cstr(label));
            break;
        case GAMES_LIST_COLUMN_COPY_LINK_BUTTON:
            gui_ui_game_copy_url_button(gui, game, m_string_get_cstr(label));
            break;
        default:
            break;
        }
    }
    if(enabled[GAMES_LIST_COLUMN_FINISHED_CHECKBOX]) {
        if(!first) {
            ImGui_SameLine();
        }
        first = false;
        gui_ui_game_finished_checkbox(
            gui,
            game,
            games_list_column[GAMES_LIST_COLUMN_FINISHED_CHECKBOX].icon);
    }
    if(enabled[GAMES_LIST_COLUMN_INSTALLED_CHECKBOX]) {
        if(!first) {
            ImGui_SameLine();
        }
        gui_ui_game_installed_checkbox(
            gui,
            game,
            games_list_column[GAMES_LIST_COLUMN_INSTALLED_CHECKBOX].icon);
    }
    m_string_clear(label);
}

// Icon with the column name when hovered, then the text, on a new line if it doesn't fit
static void gui_ui_game_cell_cluster_text(
    gui_t* gui,
    games_list_column_t col,
    const char* text,
    float32_t wrap_pos,
    const gui_game_cell_config_t* config) {
    const games_list_column_info_t* column = &games_list_column[col];
    m_string_t full;
    m_string_init_printf(full, "%s%s", column->icon, text);
    if(ImGui_GetCursorPosX() + gui->style->ItemSpacing.x +
           ImGui_CalcTextSize(m_string_get_cstr(full)).x >
       wrap_pos) {
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
    }
    m_string_clear(full);
    ImGui_TextDisabled("%s", column->icon);
    // Labels are the icon, a space and the name
    ImGui_SetItemTooltip("%s", column->label + strlen(column->icon) + 1);
    ImGui_SameLine();
    ImGui_TextUnformatted(text);
    ImGui_SameLineEx(0.0f, config->cluster_pad);
}

static void gui_ui_game_cell_cluster_versions(
    gui_t* gui,
    game_t* game,
    float32_t wrap_pos,
    const gui_game_cell_config_t* config) {
    const bool* enabled = gui->ui_state.columns_enabled;
    const bool finished = enabled[GAMES_LIST_COLUMN_FINISHED_VERSION];
    const bool installed = enabled[GAMES_LIST_COLUMN_INSTALLED_VERSION];
    if(!finished && !installed) return;
    const bool has_finished = !m_string_empty_p(game->finished);
    const bool has_installed = !m_string_empty_p(game->installed);
    bool show_finished = finished && has_finished;
    bool show_installed = installed && has_installed;

    if(enabled[GAMES_LIST_COLUMN_VERSION]) {
        // Only the ones that differ from the latest version
        const m_string_t* current = has_installed ? &game->installed : &game->version;
        show_finished = show_finished && !m_string_equal_p(game->finished, *current);
        show_installed = show_installed && !m_string_equal_p(game->installed, game->version);
    } else if(has_finished && m_string_equal_p(game->finished, game->installed)) {
        // Same version, so only once
        show_installed = !finished && installed;
    }
    if(show_finished) {
        gui_ui_game_cell_cluster_text(
            gui,
            GAMES_LIST_COLUMN_FINISHED_VERSION,
            m_string_get_cstr(game->finished),
            wrap_pos,
            config);
    }
    if(show_installed) {
        gui_ui_game_cell_cluster_text(
            gui,
            GAMES_LIST_COLUMN_INSTALLED_VERSION,
            m_string_get_cstr(game->installed),
            wrap_pos,
            config);
    }
}

static void gui_ui_game_cell_cluster(
    gui_t* gui,
    game_t* game,
    float32_t wrap_pos,
    const gui_game_cell_config_t* config) {
    const bool* enabled = gui->ui_state.columns_enabled;
    const float32_t line_start_x = ImGui_GetCursorPosX();

    if(game->archived) {
        gui_ui_game_archived_icon(gui, game);
        ImGui_SameLine();
    }
    if(game->updated) {
        gui_ui_game_updated_icon(gui, game);
        ImGui_SameLine();
    }
    if(game->unknown_tags_flag) {
        gui_ui_game_unknown_tags_icon(gui, game);
        ImGui_SameLine();
    }
    if(!m_string_empty_p(game->notes)) {
        gui_ui_game_notes_icon(gui, game);
        ImGui_SameLine();
    }
    if((enabled[GAMES_LIST_COLUMN_STATUS_AFTER_NAME] ||
        enabled[GAMES_LIST_COLUMN_STATUS_OWN_COLUMN]) &&
       game->status != GAME_STATUS_NORMAL) {
        gui_ui_game_status(gui, game);
        ImGui_SameLine();
    }
    if(!label_ptr_list_empty_p(game->labels)) {
        gui_ui_game_labels(gui, game, true, false, true);
        ImGui_SameLine();
    }

    m_string_t text;
    m_string_init(text);
    if(enabled[GAMES_LIST_COLUMN_SCORE]) {
        m_string_printf(text, "%.1f (%u)", game->score, game->votes);
        gui_ui_game_cell_cluster_text(
            gui,
            GAMES_LIST_COLUMN_SCORE,
            m_string_get_cstr(text),
            wrap_pos,
            config);
        ImGui_SetItemTooltip("Weighted: %.2f", game_score_weighted(game));
    }
    if(enabled[GAMES_LIST_COLUMN_PLAYTIME]) {
        char playtime[32];
        game_playtime_format(game->playtime, playtime, sizeof(playtime));
        if(playtime[0] != '\0') {
            gui_ui_game_cell_cluster_text(
                gui,
                GAMES_LIST_COLUMN_PLAYTIME,
                playtime,
                wrap_pos,
                config);
        }
    }
    const struct {
        games_list_column_t col;
        datestamp_t datestamp;
        const char* alt;
    } dates[] = {
        {GAMES_LIST_COLUMN_LAST_UPDATED, game->last_updated, "Unknown"},
        {GAMES_LIST_COLUMN_LAST_LAUNCHED, game->last_launched, "Never"},
        {GAMES_LIST_COLUMN_ADDED_ON, game->added_on, NULL},
    };
    for(size_t i = 0; i < ARRAY_LEN(dates); i++) {
        if(!enabled[dates[i].col]) continue;
        gui_ui_datestamp_format(gui, dates[i].datestamp, dates[i].alt, text);
        gui_ui_game_cell_cluster_text(gui, dates[i].col, m_string_get_cstr(text), wrap_pos, config);
    }
    if(enabled[GAMES_LIST_COLUMN_RATING]) {
        if(ImGui_GetCursorPosX() +
               ImGui_CalcTextSize(mdi_star mdi_star mdi_star mdi_star mdi_star).x >
           wrap_pos) {
            ImGui_Dummy((ImVec2){0.0f, 0.0f});
        }
        gui_ui_game_rating(gui, game);
        ImGui_SameLineEx(0.0f, config->cluster_pad);
    }
    if(enabled[GAMES_LIST_COLUMN_DEVELOPER]) {
        gui_ui_game_cell_cluster_text(
            gui,
            GAMES_LIST_COLUMN_DEVELOPER,
            m_string_get_cstr(game->developer),
            wrap_pos,
            config);
    }
    gui_ui_game_cell_cluster_versions(gui, game, wrap_pos, config);
    m_string_clear(text);

    // Ends the line if anything was put on it
    if(ImGui_GetCursorPosX() != line_start_x) {
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
    }
}

static void gui_ui_game_cell_hitbox(
    gui_t* gui,
    game_t* game,
    game_ptr_array_ptr shown,
    bool drag_drop,
    ImVec2 size) {
    ImGui_InvisibleButton("###game_hitbox", size, ImGuiButtonFlags_None);
    gui_ui_game_hitbox_events(gui, game, shown, drag_drop);
}

void gui_ui_game_cell(
    gui_t* gui,
    game_t* game,
    game_ptr_array_ptr shown,
    bool drag_drop,
    float32_t width,
    bool expand,
    float32_t image_height,
    const gui_game_cell_config_t* config) {
    ImGui_PushIDInt(game->id);
    ImDrawList* draw_list = ImGui_GetWindowDrawList();
    const float32_t rounding = gui_ui_size(gui, gui->app->settings->style_corner_radius);
    const ImVec2 pos = ImGui_GetCursorPos();
    const ImVec2 screen_pos = ImGui_GetCursorScreenPos();

    // Like list rows, while selecting the hitbox goes first to take all clicks over the widgets.
    // It needs the size before the content, so it uses last frame's.
    ImGuiStorage* storage = ImGui_GetStateStorage();
    const ImGuiID height_id = ImGui_GetID("###game_cell_height");
    const float32_t prev_height = ImGuiStorage_GetFloat(storage, height_id, 0.0f);
    const bool hitbox_first = game_selection_count(&gui->ui_state.selection) > 0 &&
                              prev_height > 0.0f;
    bool hitbox_hovered = false;
    bool hitbox_active = false;
    if(hitbox_first) {
        gui_ui_game_cell_hitbox(gui, game, shown, drag_drop, (ImVec2){width, prev_height});
        hitbox_hovered = ImGui_IsItemHovered(ImGuiHoveredFlags_None);
        hitbox_active = ImGui_IsItemActive();
        ImGui_SetCursorPos(pos);
    }

    // Background goes in the first channel, under the content drawn before it
    ImDrawList_ChannelsSplit(draw_list, 2);
    ImDrawList_ChannelsSetCurrent(draw_list, 1);
    ImGui_BeginGroup();

    const bool image_visible = gui_ui_game_cell_image(width, image_height, rounding);
    ImGui_IndentEx(config->side_indent);
    const float32_t wrap_pos = pos.x + width - config->side_indent;
    ImGui_PushTextWrapPos(wrap_pos);
    ImGui_Spacing();
    ImGui_Spacing();
    if(image_visible) {
        gui_ui_game_cell_overlays(gui, game, pos, width, image_height, config);
    }

    ImGui_PushFont(gui->fonts.bold);
    gui_ui_game_name(gui, game);
    ImGui_PopFont();

    if(config->action_items > 0) {
        gui_ui_game_cell_actions(gui, game, width, expand, config);
    }
    gui_ui_game_cell_cluster(gui, game, wrap_pos, config);

    if(gui->ui_state.columns_enabled[GAMES_LIST_COLUMN_NOTES]) {
        if(ImGui_IsRectVisibleBySize((ImVec2){width, config->frame_height})) {
            gui_ui_game_notes(gui, game, width - 2 * config->side_indent);
        } else {
            ImGui_Dummy((ImVec2){0.0f, config->frame_height});
        }
    }

    ImGui_PopTextWrapPos();
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_UnindentEx(config->side_indent);
    ImGui_EndGroup();

    const ImVec2 size = {width, ImGui_GetItemRectSize().y};
    ImGuiStorage_SetFloat(storage, height_id, size.y);
    if(!hitbox_first) {
        ImGui_SetCursorPos(pos);
        if(ImGui_IsRectVisibleBySize(size)) {
            gui_ui_game_cell_hitbox(gui, game, shown, drag_drop, size);
        } else {
            ImGui_Dummy(size);
        }
    }

    ImDrawList_ChannelsSetCurrent(draw_list, 0);
    const ImVec2 max = {screen_pos.x + size.x, screen_pos.y + size.y};
    const bool visible = ImGui_IsRectVisible(screen_pos, max);
    if(visible) {
        ImDrawList_AddRectFilledEx(
            draw_list,
            screen_pos,
            max,
            config->bg_color,
            rounding,
            ImDrawFlags_RoundCornersAll);
    }
    ImDrawList_ChannelsMerge(draw_list);

    // Like list rows, over the widgets so it's clear the clicks go to the selection
    if(visible && hitbox_first) {
        if(game_selection_contains(&gui->ui_state.selection, game->id)) {
            ImDrawList_AddRectFilledEx(
                draw_list,
                screen_pos,
                max,
                gui_ui_game_selected_color(gui),
                rounding,
                ImDrawFlags_RoundCornersAll);
        }
        if(hitbox_hovered) {
            ImDrawList_AddRectFilledEx(
                draw_list,
                screen_pos,
                max,
                gui_ui_game_hovered_color(gui, hitbox_active),
                rounding,
                ImDrawFlags_RoundCornersAll);
        }
    }

    ImGui_PopID();
}
