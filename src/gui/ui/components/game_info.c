#include "../_ui.h"
#include "gui/images.h"

#define GAME_INFO_POPUP_ID     "game_info"
#define GAME_INFO_VIEWER_ID    "###fullscreen_viewer"
// Without touchpad scrolling for this long, the next one is another swipe
#define GAME_INFO_SWIPE_END_MS (150)

typedef struct {
    app_t* app;
    game_id_t id;
    // Ids, so removed games don't leave dangling pointers behind
    game_id_array_t carousel;
} gui_game_info_t;

static void gui_ui_game_info_free(void* ctx) {
    gui_game_info_t* info = ctx;
    // Previews are kept loaded while shown, like Python
    app_previews_unload(info->app, info->id);
    game_id_array_clear(info->carousel);
    free(info);
}

// Datestamp text in the normal font, or alt when unset
static void gui_ui_game_info_date(gui_t* gui, datestamp_t datestamp, const char* alt) {
    if(datestamp == 0) {
        ImGui_TextUnformatted(alt);
        return;
    }
    m_string_t text;
    m_string_init(text);
    gui_ui_time_format(m_string_get_cstr(gui->app->settings->datestamp_format), datestamp, text);
    ImGui_TextUnformatted(m_string_get_cstr(text));
    m_string_clear(text);
}

static float32_t gui_ui_game_info_width(gui_t* gui) {
    return gui_ui_size(gui, 790.0f);
}

// Like Python, the content is indented by the scrollbar's width on the left and keeps room for
// it on the right even without one. Fixed, since items filling the available width would keep
// an auto resizing window from shrinking back after a scrollbar shows up.
static float32_t gui_ui_game_info_window_width(gui_t* gui) {
    return gui_ui_game_info_width(gui) + 2.0f * gui->style->ScrollbarSize +
           2.0f * gui->style->WindowPadding.x;
}

static void gui_ui_game_info_buttons(gui_t* gui, game_t* game) {
    gui_ui_game_launch_button(gui, game, mdi_play " Play", NULL);
    ImGui_SameLine();
    gui_ui_game_open_url_button(gui, game, mdi_open_in_new " Thread");
    ImGui_SameLine();
    gui_ui_game_copy_url_button(gui, game, mdi_content_copy " Link");
    ImGui_SameLine();
    ImGui_BeginDisabled(game->custom);
    if(ImGui_Button(mdi_pound " ID")) {
        char id[16];
        snprintf(id, sizeof(id), "%d", game->id);
        ImGui_SetClipboardText(id);
    }
    ImGui_EndDisabled();
    ImGui_SameLine();
    const float32_t spacing = gui_ui_size(gui, 10.0f);
    gui_ui_game_finished_checkbox(gui, game, mdi_flag_checkered " Finished");
    ImGui_SameLineEx(0.0f, spacing);
    gui_ui_game_installed_checkbox(gui, game, mdi_download " Installed");
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_BeginDisabled(game->custom);
    if(ImGui_Button(mdi_reload_alert " Recheck")) {
        gui_ui_games_recheck(gui, &game, 1);
    }
    ImGui_EndDisabled();
    ImGui_SameLine();
    if(ImGui_Button(
           game->archived ? mdi_archive_off_outline " Unarchive" :
                            mdi_archive_outline " Archive")) {
        gui_ui_game_set_archived(gui, game, !game->archived);
    }
    ImGui_SameLine();
    gui_ui_game_remove_button(gui, game, mdi_trash_can_outline " Remove");

    // Minimum width, so content doesn't shift around and clip, like Archive/Unarchive
    ImGui_Dummy((ImVec2){gui_ui_game_info_width(gui), 0.0f});
}

static void gui_ui_game_info_launch_wrapper(gui_t* gui, game_t* game) {
    ImGui_AlignTextToFramePadding();
    ImGui_TextDisabled("Exe Wrapper:");
    ImGui_SameLine();
    char hint[64];
    snprintf(hint, sizeof(hint), "Inherit default for %s", game_type[game->type].name);
    ImGui_SetNextItemWidth(-FLT_MIN);
    m_string_ptr wrapper = game->launch_wrapper[PLAT_OS];
    if(gui_ui_input_text(gui, "###launch_wrapper", hint, wrapper, ImGuiInputTextFlags_None)) {
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_launch_wrapper);
    }
    if(ImGui_BeginPopupContextItemEx(
           "###launch_wrapper_context",
           ImGuiPopupFlags_MouseButtonRight)) {
        if(gui_ui_text_context_ex(gui, wrapper, true, false)) {
            app_game_changed(gui->app, game, DB_GAMES_COLUMN_launch_wrapper);
        }
        ImGui_EndPopup();
    }
    gui_ui_hover_text(
        gui,
        "A custom command to wrap the executable path into. Useful for specifying custom ways to "
        "open it, like Wine/Proton for Windows games on Linux/macOS or a media player for "
        "animation/comic collections.\n"
        "Can also be used to specify custom arguments, to the exe or to a wrapper.\n"
        "\n"
        "Use %command% to substitute in the executable path, for example:\n"
        "- VLC.exe -LZ %command%\n"
        "- %command% -dx12\n"
        "- env WINEPREFIX=/path/to/prefix wine %command%\n"
        "\n"
        "This is a game-specific override. You can setup default wrappers in Settings > Files > "
        "Exe wrappers, which will also auto-detect Wine/Proton runners on Linux/macOS.",
        NULL,
        false);
}

// Wrapped after path separators to fit in its column, which Dear ImGui doesn't break at, later lines
// start where the first one did
static void gui_ui_game_info_exe_path(const char* path) {
    const float32_t start_x = ImGui_GetCursorPosX();
    const float32_t avail = ImGui_GetContentRegionAvail().x;
    // Parts too long for a line on their own wrap anywhere
    ImGui_PushTextWrapPos(start_x + avail);
    float32_t used = 0.0f;
    const char* segment = path;
    while(*segment != '\0') {
        const char* end = segment + strcspn(segment, "/\\");
        if(*end != '\0') {
            end++;
        }
        const float32_t width = ImGui_CalcTextSizeEx(segment, end, false, -1.0f).x;
        if(used > 0.0f) {
            if(used + width > avail) {
                ImGui_SetCursorPosX(start_x);
                used = 0.0f;
            } else {
                ImGui_SameLineEx(0.0f, 0.0f);
            }
        }
        ImGui_TextUnformattedEx(segment, end);
        used += width;
        segment = end;
    }
    ImGui_PopTextWrapPos();
}

// Ends the details table, after the labels on the right so the executables can go below them with
// the full width, like Python
static void gui_ui_game_info_executables(gui_t* gui, game_t* game, float32_t labels_end_y) {
    ImGui_AlignTextToFramePadding();
    ImGui_TextDisabled("Executables:");
    ImGui_SameLine();
    if(ImGui_Button(mdi_folder_edit_outline " Add")) {
        gui_ui_games_exe_add(gui, &game, 1);
    }
    ImGui_SameLine();
    gui_ui_game_open_folder_button(gui, game, mdi_folder_open_outline " Open Folder", NULL);
    ImGui_SameLine();
    ImGui_BeginDisabled(m_string_list_empty_p(game->executables));
    if(ImGui_Button(mdi_folder_remove_outline " Clear")) {
        app_game_exes_clear(gui->app, game);
    }
    ImGui_EndDisabled();

    // Removed after the loop, the list is being iterated
    const m_string_t* remove = NULL;
    int32_t i = 0;
    bool ended_table = false;
    for each(m_string_t*, executable, m_string_list_t, game->executables) {
        const float32_t y = ImGui_GetCursorPosY();
        if(!ended_table && y >= labels_end_y) {
            ImGui_EndTable();
            ended_table = true;
            ImGui_SetCursorPosY(y);
        }
        ImGui_PushIDInt(i++);
        gui_ui_game_launch_button(gui, game, mdi_play, m_string_get_cstr(*executable));
        ImGui_SameLine();
        gui_ui_game_open_folder_button(
            gui,
            game,
            mdi_folder_open_outline,
            m_string_get_cstr(*executable));
        ImGui_SameLine();
        if(ImGui_Button(mdi_folder_remove_outline)) {
            remove = executable;
        }
        ImGui_SameLine();
        gui_ui_game_info_exe_path(m_string_get_cstr(*executable));
        ImGui_PopID();
    }
    if(!ended_table) {
        const float32_t y = MAX(ImGui_GetCursorPosY(), labels_end_y);
        ImGui_EndTable();
        ImGui_SetCursorPosY(y);
    }
    if(remove != NULL) {
        m_string_t executable;
        m_string_init_set(executable, *remove);
        app_game_exe_remove(gui->app, game, m_string_get_cstr(executable));
        m_string_clear(executable);
    }
}

static void gui_ui_game_info_labels(gui_t* gui, game_t* game) {
    ImGui_BeginGroup();
    ImGui_AlignTextToFramePadding();
    ImGui_TextDisabled("Labels:");
    ImGui_SameLine();
    if(label_ptr_list_empty_p(game->labels)) {
        ImGui_Button("Right click to add");
    } else {
        gui_ui_game_labels(gui, game, true, false, false);
    }
    ImGui_EndGroup();
    if(ImGui_BeginPopupContextItemEx("###labels_context", ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_game_labels_select(gui, game, NULL);
        ImGui_EndPopup();
    }
}

static void gui_ui_game_info_details(gui_t* gui, game_t* game) {
    if(!ImGui_BeginTable("###details", 2, ImGuiTableFlags_None)) return;
    ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
    ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Version:");
    ImGui_SameLine();
    if(game->updated) {
        gui_ui_game_updated_icon(gui, game);
        ImGui_SameLine();
    }
    if(game->unknown_tags_flag) {
        gui_ui_game_unknown_tags_icon(gui, game);
        ImGui_SameLine();
    }
    ImGui_TextUnformatted(m_string_get_cstr(game->version));
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Added On:");
    ImGui_SameLine();
    gui_ui_game_info_date(gui, game->added_on, "");

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Developer:");
    ImGui_SameLine();
    ImGui_TextUnformatted(m_string_get_cstr(game->developer));
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Last Updated:");
    ImGui_SameLine();
    gui_ui_game_info_date(gui, game->last_updated, "Unknown");

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Status:");
    ImGui_SameLine();
    ImGui_TextUnformatted(game_status[game->status].name);
    ImGui_SameLine();
    gui_ui_game_status(gui, game);
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Last Launched:");
    ImGui_SameLine();
    gui_ui_game_info_date(gui, game->last_launched, "Never");
    if(ImGui_IsItemClicked()) {
        game->last_launched = datestamp_from_timestamp(time(NULL));
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_last_launched);
        m_string_list_t arguments;
        m_string_list_init(arguments);
        m_string_list_push_back(arguments, M_STRING_CTE("date set manually"));
        app_game_add_timeline_event(gui->app, game, GAME_TIMELINE_EVENT_LAUNCHED, arguments);
        m_string_list_clear(arguments);
    }
    gui_ui_hover_text(gui, "Click to set as launched right now!", NULL, false);

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Forum Score:");
    ImGui_SameLine();
    ImGui_Text("%.1f/5", (double)game->score);
    ImGui_SameLine();
    ImGui_TextDisabled("(%u)", game->votes);
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Playtime:");
    ImGui_SameLine();
    char playtime[32];
    game_playtime_format(app_game_playtime(gui->app, game), playtime, sizeof(playtime));
    ImGui_TextUnformatted(playtime[0] != '\0' ? playtime : "None");

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Type:");
    ImGui_SameLine();
    gui_ui_game_type(gui, game, true);
    ImGui_TableNextColumn();
    ImGui_TextDisabled("Personal Rating:");
    ImGui_SameLine();
    gui_ui_game_rating(gui, game);

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    gui_ui_game_info_launch_wrapper(gui, game);
    ImGui_TableNextColumn();
    gui_ui_game_tab(gui, game);

    ImGui_TableNextRow();
    ImGui_TableSetColumnIndex(1);
    gui_ui_game_info_labels(gui, game);
    const float32_t labels_end_y = ImGui_GetCursorPosY();
    ImGui_TableSetColumnIndex(0);
    gui_ui_game_info_executables(gui, game, labels_end_y);
}

static void gui_ui_game_info_text_tab(m_string_ptr text, const char* missing) {
    ImGui_Spacing();
    if(m_string_empty_p(text)) {
        ImGui_TextDisabled("%s", missing);
    } else {
        ImGui_TextUnformatted(m_string_get_cstr(text));
    }
}

// Domain of F95zone links in downloads
#define GAME_INFO_F95ZONE_HOST "https://f95zone.to"

static void gui_ui_game_info_download_link(gui_t* gui, game_t* game, game_download_link_ptr link) {
    // Missing links go to the thread
    const char* url = m_string_empty_p(link->url) ? m_string_get_cstr(game->url) :
                                                    m_string_get_cstr(link->url);
    const char* icon = mdi_link;
    bool copyable = true;
    if(strncmp(url, "//", 2) == 0) {
        // Unlike Python, XPath expressions for masked links aren't resolved with the integrated
        // browser, as F95zone is dropping regular downloads. The thread has them for now.
        url = m_string_get_cstr(game->url);
        copyable = false;
        if(strstr(m_string_get_cstr(link->url), GAME_INFO_F95ZONE_HOST "/dl/") != NULL) {
            icon = mdi_domino_mask;
        }
    } else if(strncmp(url, GAME_INFO_F95ZONE_HOST "/", strlen(GAME_INFO_F95ZONE_HOST "/")) == 0) {
        icon = mdi_open_in_app;
    }

    char text[256];
    snprintf(text, sizeof(text), "%s%s", icon, m_string_get_cstr(link->label));
    if(ImGui_GetContentRegionAvail().x < ImGui_CalcTextSize(text).x + gui_ui_size(gui, 20.0f)) {
        ImGui_NewLine();
    }
    const bool clicked = ImGui_SmallButton(text);
    if(copyable && ImGui_IsItemClickedEx(ImGuiMouseButton_Middle)) {
        ImGui_SetClipboardText(url);
    } else if(clicked) {
        app_open_webpage(gui->app, url);
    }
}

static void gui_ui_game_info_downloads(gui_t* gui, game_t* game) {
    ImGui_Spacing();
    ImGui_TextUnformatted("RPDL Torrents:");
    ImGui_SameLine();
    if(ImGui_SmallButton(mdi_magnify "Search")) {
        gui_ui_rpdl_search_open(gui, game);
    }
    ImGui_Spacing();
    ImGui_TextUnformatted("F95zone Donor DDL:");
    ImGui_SameLine();
    if(ImGui_SmallButton(mdi_cloud_check_variant_outline "Check")) {
        gui_ui_ddl_open(gui, game);
    }
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted("Regular Downloads:");
    ImGui_SameLine();
    gui_ui_hover_text(
        gui,
        "Left clicking opens the webpage in your chosen browser.\n"
        "Middle clicking copies the link to your clipboard.\n\n"
        "There's 2 types of links that work slightly different:\n" mdi_domino_mask
        "Masked: CAPTCHA protected link, opens the thread to find it there\n" mdi_open_in_app
        "Forum: Link internal to F95zone, no special processing\n",
        "(?)",
        false);
    ImGui_SameLine();
    if(ImGui_SmallButton(mdi_open_in_new "Open thread")) {
        app_open_webpage(gui->app, m_string_get_cstr(game->url));
    }
    ImGui_Spacing();

    if(game_download_list_empty_p(game->downloads)) {
        ImGui_TextDisabled(
            "Either this game doesn't have regular downloads, or the thread is not formatted "
            "properly!");
        return;
    }
    bool can_add_spacing = false;
    int32_t i = 0;
    for each(game_download_t*, download, game_download_list_t, game->downloads) {
        ImGui_PushIDInt(i++);
        if(game_download_link_list_empty_p((*download)->links)) {
            // Headings between groups of downloads
            if(can_add_spacing) {
                ImGui_TextUnformatted("");
            }
            ImGui_TextUnformatted(m_string_get_cstr((*download)->text));
            ImGui_Spacing();
            ImGui_Spacing();
            can_add_spacing = false;
        } else {
            can_add_spacing = true;
            ImGui_Text("%s:", m_string_get_cstr((*download)->text));
            int32_t j = 0;
            for each(game_download_link_t*, link, game_download_link_list_t, (*download)->links) {
                ImGui_PushIDInt(j++);
                ImGui_SameLine();
                gui_ui_game_info_download_link(gui, game, *link);
                ImGui_PopID();
            }
        }
        ImGui_PopID();
    }
}

static void gui_ui_game_info_notes(gui_t* gui, game_t* game) {
    ImGui_Spacing();
    size_t lines = 1;
    for(const char* c = m_string_get_cstr(game->notes); *c != '\0'; c++) {
        lines += *c == '\n';
    }
    const float32_t content_height = ImGui_GetTextLineHeight() * (float32_t)lines +
                                     ImGui_GetFrameHeightWithSpacing() +
                                     gui->style->FramePadding.y * 4.0f;
    const float32_t available_height = ImGui_GetContentRegionAvail().y - gui->style->ItemSpacing.y;
    if(gui_ui_input_text_multiline(
           gui,
           "###notes",
           game->notes,
           (ImVec2){-FLT_MIN, MAX(available_height, content_height)},
           ImGuiInputTextFlags_None)) {
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_notes);
    }
    if(ImGui_BeginPopupContextItemEx("###notes_context", ImGuiPopupFlags_MouseButtonRight)) {
        if(gui_ui_text_context(gui, game->notes, true)) {
            app_game_changed(gui->app, game, DB_GAMES_COLUMN_notes);
        }
        ImGui_EndPopup();
    }
}

typedef struct {
    ImVec2 min;
    ImVec2 max;
} gui_game_info_rect_t;

// Boxes around the icons connected by a line, and boxes around the texts, like Python
static void gui_ui_game_info_timeline_decorations(
    gui_t* gui,
    const gui_game_info_rect_t* icons,
    const gui_game_info_rect_t* texts,
    size_t count) {
    ImDrawList* draw_list = ImGui_GetWindowDrawList();
    const ImU32 color = ImGui_GetColorU32ImVec4(gui->app->settings->style_border);
    const float32_t thickness = gui->style->FrameBorderSize;
    const float32_t rounding = gui->style->FrameRounding;
    const float32_t padding = gui_ui_size(gui, 3.0f);
    const float32_t extra = gui_ui_size(gui, 2.0f);
    for(size_t i = 0; i < count; i++) {
        const gui_game_info_rect_t* icon = &icons[i];
        ImDrawList_AddRectEx(
            draw_list,
            (ImVec2){icon->min.x - padding, icon->min.y - padding},
            (ImVec2){icon->max.x + padding, icon->max.y + padding},
            color,
            rounding,
            thickness,
            ImDrawFlags_None);
        if(i > 0) {
            const gui_game_info_rect_t* prev = &icons[i - 1];
            ImDrawList_AddLineEx(
                draw_list,
                (ImVec2){(prev->min.x + prev->max.x) / 2.0f, prev->max.y + padding},
                (ImVec2){(icon->min.x + icon->max.x) / 2.0f, icon->min.y - padding},
                color,
                thickness,
                ImDrawFlags_None);
        }
        const gui_game_info_rect_t* text = &texts[i];
        ImDrawList_AddRectEx(
            draw_list,
            (ImVec2){text->min.x - padding - extra, text->min.y - padding},
            (ImVec2){text->max.x + padding + extra, text->max.y + padding},
            color,
            rounding,
            thickness,
            ImDrawFlags_None);
    }
}

static void gui_ui_game_info_timeline_filter(gui_t* gui) {
    if(ImGui_Button(mdi_eye_off_outline " Hide events")) {
        ImGui_OpenPopup("###timeline_filter", ImGuiPopupFlags_None);
    }
    if(!ImGui_BeginPopup("###timeline_filter", ImGuiWindowFlags_None)) return;
    bool* hidden = gui->app->settings->hidden_timeline_events;
    for(game_timeline_event_type_t type = 1; type < _GAME_TIMELINE_EVENT_MAX; type++) {
        ImGui_PushIDInt(type);
        if(gui_ui_checkbox(gui, "###hidden", &hidden[type])) {
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_hidden_timeline_events);
        }
        ImGui_SameLine();
        ImGui_Text(
            "%s %s",
            game_timeline_event_type[type].icon,
            game_timeline_event_type[type].name);
        ImGui_PopID();
    }
    ImGui_EndPopup();
}

typedef struct {
    gui_game_info_rect_t* icons;
    gui_game_info_rect_t* texts;
    size_t count;
    size_t capacity;
} gui_game_info_timeline_t;

static void gui_ui_game_info_timeline_event(
    gui_t* gui,
    gui_game_info_timeline_t* timeline,
    timestamp_t timestamp,
    game_timeline_event_type_t type,
    const char* message,
    bool spacing) {
    const char* icon = game_timeline_event_type[type].icon;
    const ImColor4 accent = gui->app->settings->style_accent;
    m_string_t date;
    m_string_init(date);

    if(gui->app->settings->compact_timeline) {
        gui_ui_time_format(
            m_string_get_cstr(gui->app->settings->timestamp_format),
            timestamp,
            date);
        ImGui_PushFont(gui->fonts.mono);
        ImGui_TextDisabled("%s", m_string_get_cstr(date));
        ImGui_PopFont();
        ImGui_SameLine();
        ImGui_TextColored(accent, "%s", icon);
        ImGui_SameLine();
        ImGui_TextUnformatted(message);
        m_string_clear(date);
        return;
    }

    if(timeline->count == timeline->capacity) {
        timeline->capacity = MAX(timeline->capacity * 2, 16);
        timeline->icons = realloc(timeline->icons, timeline->capacity * sizeof(*timeline->icons));
        timeline->texts = realloc(timeline->texts, timeline->capacity * sizeof(*timeline->texts));
    }
    gui_game_info_rect_t* icon_rect = &timeline->icons[timeline->count];
    gui_game_info_rect_t* text_rect = &timeline->texts[timeline->count];
    timeline->count++;

    ImGui_Dummy((ImVec2){0.0f, 0.0f});
    ImGui_SameLine();
    const ImVec2 icon_pos = ImGui_GetCursorScreenPos();
    ImGui_TextColored(accent, "%s", icon);
    const ImVec2 icon_size = ImGui_GetItemRectSize();
    *icon_rect = (gui_game_info_rect_t){
        icon_pos,
        {icon_pos.x + icon_size.x, icon_pos.y + icon_size.y},
    };

    ImGui_SameLineEx(0.0f, gui_ui_size(gui, 15.0f));
    const ImVec2 date_pos = ImGui_GetCursorScreenPos();
    gui_ui_time_format(m_string_get_cstr(gui->app->settings->datestamp_format), timestamp, date);
    ImGui_TextDisabled("%s", m_string_get_cstr(date));
    const ImVec2 date_size = ImGui_GetItemRectSize();
    gui_ui_time_format(m_string_get_cstr(gui->app->settings->timestamp_format), timestamp, date);
    gui_ui_hover_text(gui, m_string_get_cstr(date), NULL, false);

    const ImVec2 message_pos = {date_pos.x, date_pos.y + date_size.y - gui_ui_size(gui, 2.0f)};
    ImGui_SetCursorScreenPos(message_pos);
    ImGui_TextUnformatted(message);
    const ImVec2 message_size = ImGui_GetItemRectSize();
    *text_rect = (gui_game_info_rect_t){
        date_pos,
        {MAX(date_pos.x + date_size.x, message_pos.x + message_size.x),
         message_pos.y + message_size.y},
    };
    if(spacing) {
        ImGui_Dummy((ImVec2){0.0f, gui_ui_size(gui, 10.0f)});
    }
    m_string_clear(date);
}

static void gui_ui_game_info_timeline(gui_t* gui, game_t* game) {
    ImGui_Spacing();
    gui_ui_game_info_timeline_filter(gui);
    ImGui_Dummy(
        (ImVec2){0.0f, gui->app->settings->compact_timeline ? 0.0f : gui_ui_size(gui, 6.0f)});

    const bool* hidden = gui->app->settings->hidden_timeline_events;
    gui_game_info_timeline_t timeline = {};
    m_string_t message;
    m_string_init(message);
    for each(game_timeline_event_t*, event, game_timeline_event_list_t, game->timeline_events) {
        if(hidden[(*event)->type]) continue;
        game_timeline_event_format(event, message);
        gui_ui_game_info_timeline_event(
            gui,
            &timeline,
            (*event)->timestamp,
            (*event)->type,
            m_string_get_cstr(message),
            true);
    }
    // Not stored as an event, it comes from when the game was added
    if(!hidden[GAME_TIMELINE_EVENT_ADDED]) {
        gui_ui_game_info_timeline_event(
            gui,
            &timeline,
            game->added_on,
            GAME_TIMELINE_EVENT_ADDED,
            game_timeline_event_type[GAME_TIMELINE_EVENT_ADDED].template,
            false);
    }
    m_string_clear(message);

    gui_ui_game_info_timeline_decorations(gui, timeline.icons, timeline.texts, timeline.count);
    free(timeline.icons);
    free(timeline.texts);
}

static void gui_ui_game_info_reviews(gui_t* gui, game_t* game) {
    ImGui_Spacing();
    if(game_review_list_empty_p(game->reviews)) {
        ImGui_TextDisabled("This game doesn't have any reviews yet!");
        return;
    }

    const ImColor4 accent = gui->app->settings->style_accent;
    gui_game_info_timeline_t boxes = {};
    m_string_t date;
    m_string_init(date);
    ImDrawList* draw_list = ImGui_GetWindowDrawList();
    const ImU32 border = ImGui_GetColorU32ImVec4(gui->app->settings->style_border);
    const float32_t padding = gui_ui_size(gui, 3.0f);
    const float32_t extra = gui_ui_size(gui, 2.0f);

    ImGui_Dummy((ImVec2){0.0f, gui_ui_size(gui, 6.0f)});
    int32_t i = 0;
    for each(game_review_t*, review, game_review_list_t, game->reviews) {
        ImGui_PushIDInt(i++);
        const char* icon = (*review)->score > 3.0f  ? mdi_thumb_up :
                           (*review)->score == 3.0f ? mdi_approximately_equal :
                                                      mdi_thumb_down;
        if(boxes.count == boxes.capacity) {
            boxes.capacity = MAX(boxes.capacity * 2, 16);
            boxes.icons = realloc(boxes.icons, boxes.capacity * sizeof(*boxes.icons));
            boxes.texts = realloc(boxes.texts, boxes.capacity * sizeof(*boxes.texts));
        }

        ImGui_Dummy((ImVec2){0.0f, 0.0f});
        ImGui_SameLine();
        const ImVec2 icon_pos = ImGui_GetCursorScreenPos();
        ImGui_TextColored(accent, "%s", icon);
        const ImVec2 icon_size = ImGui_GetItemRectSize();
        boxes.icons[boxes.count] = (gui_game_info_rect_t){
            icon_pos,
            {icon_pos.x + icon_size.x, icon_pos.y + icon_size.y},
        };

        ImGui_SameLineEx(0.0f, gui_ui_size(gui, 15.0f));
        const ImVec2 header_pos = ImGui_GetCursorScreenPos();
        ImGui_PushFont(gui->fonts.bold);
        ImGui_TextColored(accent, "%s", m_string_get_cstr((*review)->user));
        ImGui_PopFont();
        ImGui_SameLine();
        ImGui_SetCursorPosY(ImGui_GetCursorPosY() + gui_ui_size(gui, 3.5f));
        ImGui_BeginGroup();
        gui_ui_time_format(
            m_string_get_cstr(gui->app->settings->datestamp_format),
            (*review)->timestamp,
            date);
        ImGui_TextDisabled("%s", m_string_get_cstr(date));
        gui_ui_time_format(
            m_string_get_cstr(gui->app->settings->timestamp_format),
            (*review)->timestamp,
            date);
        gui_ui_hover_text(gui, m_string_get_cstr(date), NULL, false);
        ImGui_SameLine();
        float32_t score = (*review)->score;
        ImGui_PushItemFlag(ImGuiItemFlags_Disabled, true);
        gui_ui_rating(gui, "###review_score", &score);
        ImGui_PopItemFlag();
        ImGui_EndGroup();
        ImGui_Spacing();

        const float32_t message_y = ImGui_GetCursorScreenPos().y;
        ImGui_SetCursorScreenPos((ImVec2){header_pos.x, message_y});
        ImGui_TextUnformatted(m_string_get_cstr((*review)->message));
        if((*review)->likes > 0) {
            ImGui_SetCursorScreenPos((ImVec2){header_pos.x, ImGui_GetCursorScreenPos().y});
            ImGui_TextDisabled(
                "Liked by %u user%s",
                (*review)->likes,
                (*review)->likes == 1 ? "" : "s");
        }
        const float32_t final_x = ImGui_GetCursorScreenPos().x + ImGui_GetContentRegionAvail().x -
                                  gui_ui_size(gui, 2.0f);
        const float32_t final_y = ImGui_GetCursorScreenPos().y - gui_ui_size(gui, 2.0f);
        boxes.texts[boxes.count] = (gui_game_info_rect_t){header_pos, {final_x, final_y}};
        boxes.count++;
        ImDrawList_AddLineEx(
            draw_list,
            (ImVec2){header_pos.x - padding - extra, message_y - padding},
            (ImVec2){final_x + padding + extra, message_y - padding},
            border,
            gui->style->FrameBorderSize,
            ImDrawFlags_None);
        ImGui_Dummy((ImVec2){0.0f, gui_ui_size(gui, 16.0f)});
        ImGui_PopID();
    }
    m_string_clear(date);

    if((size_t)game->reviews_total > game_review_list_size(game->reviews)) {
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
        ImGui_SameLine();
        ImGui_BeginGroup();
        ImGui_TextColored(accent, "%s", mdi_open_in_new);
        ImGui_SameLineEx(0.0f, gui_ui_size(gui, 10.0f));
        ImGui_Text(
            "Read %zu more reviews in forum thread ",
            (size_t)game->reviews_total - game_review_list_size(game->reviews));
        ImGui_EndGroup();
        if(ImGui_IsItemClicked()) {
            m_string_t url;
            m_string_init_printf(url, "%s/reviews/page-2", m_string_get_cstr(game->url));
            app_open_webpage(gui->app, m_string_get_cstr(url));
            m_string_clear(url);
        }
    }

    gui_ui_game_info_timeline_decorations(gui, boxes.icons, boxes.texts, boxes.count);
    free(boxes.icons);
    free(boxes.texts);
}

static void gui_ui_game_info_tags(gui_t* gui, game_t* game) {
    ImGui_Spacing();
    if(m_bitset_popcount(game->tags) == 0) {
        ImGui_TextDisabled("This game has no tags!");
    } else {
        gui_ui_game_tags(gui, game);
    }
    if(m_string_list_empty_p(game->unknown_tags)) return;

    ImGui_Spacing();
    char label[64];
    snprintf(label, sizeof(label), "Unknown tags (%zu)", m_string_list_size(game->unknown_tags));
    if(!ImGui_TreeNode(label)) return;
    if(ImGui_Button(mdi_tag_multiple_outline " Copy")) {
        m_string_t joined;
        m_string_init(joined);
        for each(m_string_t*, tag, m_string_list_t, game->unknown_tags) {
            if(!m_string_empty_p(joined)) {
                m_string_cat(joined, ", ");
            }
            m_string_cat(joined, *tag);
        }
        ImGui_SetClipboardText(m_string_get_cstr(joined));
        m_string_clear(joined);
    }
    for each(m_string_t*, tag, m_string_list_t, game->unknown_tags) {
        ImGui_Text("- %s", m_string_get_cstr(*tag));
    }
    ImGui_TreePop();
}

static void gui_ui_game_info_make_f95zone(gui_t* gui, game_t* game) {
    const char* error = app_game_make_f95zone(gui->app, game);
    if(error != NULL) {
        gui_ui_msgbox_push(
            gui,
            msgbox_init(MSGBOX_LEVEL_WARN, "Invalid URL", error),
            NULL,
            0,
            NULL,
            NULL);
    }
}

// Right aligned to the end of the widest label, like Python
static void gui_ui_game_info_custom_label(float32_t end_x, const char* label) {
    ImGui_SetCursorPosX(end_x - ImGui_CalcTextSize(label).x);
    ImGui_AlignTextToFramePadding();
    ImGui_TextUnformatted(label);
    ImGui_SameLine();
}

static void gui_ui_game_info_custom_text(
    gui_t* gui,
    game_t* game,
    const char* id,
    m_string_ptr value,
    db_games_column_t column,
    bool icons) {
    ImGui_PushID(id);
    bool changed = gui_ui_input_text(gui, id, NULL, value, ImGuiInputTextFlags_None);
    if(ImGui_BeginPopupContextItemEx("###context", ImGuiPopupFlags_MouseButtonRight)) {
        changed = gui_ui_text_context_ex(gui, value, true, icons) || changed;
        ImGui_EndPopup();
    }
    ImGui_PopID();
    if(changed) {
        app_game_changed(gui->app, game, column);
    }
}

static void gui_ui_game_info_custom_text_multiline(
    gui_t* gui,
    game_t* game,
    const char* id,
    m_string_ptr value,
    db_games_column_t column) {
    ImGui_PushID(id);
    bool changed = gui_ui_input_text_multiline(
        gui,
        id,
        value,
        (ImVec2){-FLT_MIN, 0.0f},
        ImGuiInputTextFlags_None);
    if(ImGui_BeginPopupContextItemEx("###context", ImGuiPopupFlags_MouseButtonRight)) {
        changed = gui_ui_text_context(gui, value, true) || changed;
        ImGui_EndPopup();
    }
    ImGui_PopID();
    if(changed) {
        app_game_changed(gui->app, game, column);
    }
}

static void gui_ui_game_info_custom_status(gui_t* gui, game_t* game) {
    if(!ImGui_BeginCombo("###status", game_status[game->status].name, ImGuiComboFlags_None))
        return;
    for(game_status_t status = 1; status < _GAME_STATUS_MAX; status++) {
        const bool selected = status == game->status;
        char id[32];
        snprintf(id, sizeof(id), "###status_%d", status);
        const ImVec2 pos = ImGui_GetCursorPos();
        if(ImGui_SelectableEx(id, selected, ImGuiSelectableFlags_None, (ImVec2){})) {
            game->status = status;
            app_game_changed(gui->app, game, DB_GAMES_COLUMN_status);
        }
        if(selected) {
            ImGui_SetItemDefaultFocus();
        }
        ImGui_SetCursorPos(pos);
        ImGui_TextColored(game_status[status].color, "%s", game_status[status].icon);
        ImGui_SameLine();
        ImGui_TextUnformatted(game_status[status].name);
    }
    ImGui_EndCombo();
}

static void gui_ui_game_info_custom_type(gui_t* gui, game_t* game) {
    if(!ImGui_BeginCombo("###type", game_type[game->type].name, ImGuiComboFlags_None)) return;
    game_category_t category = 0;
    for(size_t i = 0; i < game_types_ordered_count; i++) {
        const game_type_t type = game_types_ordered[i];
        if(game_type[type].category != category) {
            category = game_type[type].category;
            ImGui_TextUnformatted(game_category_name[category]);
        }
        const bool selected = type == game->type;
        char id[32];
        snprintf(id, sizeof(id), "###type_%d", type);
        const ImVec2 pos = ImGui_GetCursorPos();
        if(ImGui_SelectableEx(id, selected, ImGuiSelectableFlags_None, (ImVec2){})) {
            game->type = type;
            app_game_changed(gui->app, game, DB_GAMES_COLUMN_type);
        }
        if(selected) {
            ImGui_SetItemDefaultFocus();
        }
        ImGui_SetCursorPos(pos);
        gui_ui_framed_text_begin(gui, game_type[type].color, false);
        ImGui_SmallButton(game_type[type].name);
        gui_ui_framed_text_end(gui, false);
    }
    ImGui_EndCombo();
}

static void gui_ui_game_info_custom_tags(gui_t* gui, game_t* game) {
    const game_tag_t* tags;
    const size_t count = game_tags_sorted(&tags);
    for(size_t i = 0; i < count; i++) {
        ImGui_PushIDInt(tags[i]);
        bool value = m_bitset_get(game->tags, tags[i]);
        if(gui_ui_checkbox(gui, "###tag_set", &value)) {
            m_bitset_set_at(game->tags, tags[i], value);
            app_game_changed(gui->app, game, DB_GAMES_COLUMN_tags);
        }
        ImGui_SameLine();
        gui_ui_tag(gui, tags[i], false, false);
        ImGui_PopID();
    }
}

static void gui_ui_game_info_custom_last_updated(gui_t* gui, game_t* game) {
    const time_t current = game->last_updated;
    struct tm date = *localtime(&current);
    int32_t day = date.tm_mday;
    int32_t month = date.tm_mon + 1;
    int32_t year = date.tm_year + 1900;
    const float32_t frame_height = ImGui_GetFrameHeight();
    ImGui_SetNextItemWidth(1.5f * frame_height);
    ImGui_DragIntEx("###last_updated_day", &day, 0.05f, 1, 31, "%d", ImGuiSliderFlags_None);
    ImGui_SameLine();
    ImGui_SetNextItemWidth(1.5f * frame_height);
    ImGui_DragIntEx("###last_updated_month", &month, 0.03f, 1, 12, "%d", ImGuiSliderFlags_None);
    ImGui_SameLine();
    ImGui_SetNextItemWidth(2.0f * frame_height);
    ImGui_DragIntEx("###last_updated_year", &year, 0.05f, 1970, 9999, "%d", ImGuiSliderFlags_None);
    day = CLAMP(day, 1, 31);
    month = CLAMP(month, 1, 12);
    year = CLAMP(year, 1970, 9999);
    if(day == date.tm_mday && month == date.tm_mon + 1 && year == date.tm_year + 1900) return;
    const datestamp_t changed = datestamp_with_date(game->last_updated, day, month, year);
    if(changed != 0) {
        game->last_updated = changed;
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_last_updated);
    }
}

static void gui_ui_game_info_custom_fields(gui_t* gui, game_t* game) {
    const float32_t spacing = gui->style->ItemSpacing.x * 2.0f;
    ImGui_PushItemWidth(-FLT_MIN);
    const float32_t end_x = ImGui_GetCursorPosX() + ImGui_CalcTextSize("Description:").x;

    gui_ui_game_info_custom_label(end_x, "URL:");
    gui_ui_game_info_custom_text(gui, game, "###url", game->url, DB_GAMES_COLUMN_url, false);

    gui_ui_game_info_custom_label(end_x, "Name:");
    ImGui_SetNextItemWidth(ImGui_GetContentRegionAvail().x - gui_ui_size(gui, 120.0f));
    gui_ui_game_info_custom_text(gui, game, "###name", game->name, DB_GAMES_COLUMN_name, false);
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_TextUnformatted("Score:");
    ImGui_SameLine();
    if(ImGui_DragFloatEx(
           "###score",
           &game->score,
           0.01f,
           0.0f,
           5.0f,
           "%.1f/5",
           ImGuiSliderFlags_AlwaysClamp)) {
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_score);
    }

    gui_ui_game_info_custom_label(end_x, "Version:");
    ImGui_SetNextItemWidth(ImGui_GetContentRegionAvail().x / 3.5f);
    gui_ui_game_info_custom_text(
        gui,
        game,
        "###version",
        game->version,
        DB_GAMES_COLUMN_version,
        false);
    if(m_string_empty_p(game->version)) {
        m_string_set(game->version, "N/A");
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_version);
    }
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_TextUnformatted("Developer:");
    ImGui_SameLine();
    ImGui_SetNextItemWidth(ImGui_GetContentRegionAvail().x / 2.1f);
    gui_ui_game_info_custom_text(
        gui,
        game,
        "###developer",
        game->developer,
        DB_GAMES_COLUMN_developer,
        false);
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_TextUnformatted("Status:");
    ImGui_SameLine();
    gui_ui_game_info_custom_status(gui, game);

    gui_ui_game_info_custom_label(end_x, "Tags:");
    ImGui_Button("Right click");
    if(ImGui_BeginPopupContextItemEx("###tags_context", ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_game_info_custom_tags(gui, game);
        ImGui_EndPopup();
    }
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_TextUnformatted("Updated:");
    ImGui_SameLine();
    if(gui_ui_checkbox(gui, "###updated", &game->updated)) {
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_updated);
    }
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_TextUnformatted("Last Updated:");
    ImGui_SameLine();
    gui_ui_game_info_custom_last_updated(gui, game);
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_TextUnformatted("Type:");
    ImGui_SameLine();
    gui_ui_game_info_custom_type(gui, game);

    gui_ui_game_info_custom_label(end_x, "Description:");
    gui_ui_game_info_custom_text_multiline(
        gui,
        game,
        "###description",
        game->description,
        DB_GAMES_COLUMN_description);

    gui_ui_game_info_custom_label(end_x, "Changelog:");
    gui_ui_game_info_custom_text_multiline(
        gui,
        game,
        "###changelog",
        game->changelog,
        DB_GAMES_COLUMN_changelog);

    ImGui_PopItemWidth();
}

static void gui_ui_game_info_custom(gui_t* gui, game_t* game) {
    if(game->custom) {
        ImGui_TextUnformatted(
            "This is a custom game. You can edit all its details below (except downloads). If you "
            "wish to convert it back to a F95zone game, then make sure to fill the game url with a "
            "valid F95zone thread url before pressing the button below.");
        if(ImGui_Button(mdi_puzzle_remove " Convert to F95zone game")) {
            gui_ui_game_info_make_f95zone(gui, game);
        }
        ImGui_TextUnformatted("");
        gui_ui_game_info_custom_fields(gui, game);
    } else {
        ImGui_TextUnformatted(
            "Here you have the option to convert this game to a custom game. Custom games are not "
            "checked for updates and become untied from F95zone. This is useful for games that "
            "have been removed for breaking forum rules, or for adding games from other platforms "
            "to your library. Custom games allow you to edit all their details (except downloads) "
            "that would normally be fetched from F95zone.");
        if(ImGui_Button(mdi_puzzle_check " Convert to custom game")) {
            app_game_make_custom(gui->app, game);
        }
    }
}

static void gui_ui_game_info_tabs(gui_t* gui, game_t* game) {
    if(!ImGui_BeginTabBar("Details", ImGuiTabBarFlags_None)) return;

    if(ImGui_BeginTabItem(
           m_string_empty_p(game->changelog) ? mdi_clipboard_text_off_outline
               " Changelog###changelog" :
                                               mdi_clipboard_text_outline " Changelog###changelog",
           NULL,
           ImGuiTabItemFlags_None)) {
        gui_ui_game_info_text_tab(
            game->changelog,
            "Either this game doesn't have a changelog, or the thread is not formatted properly!");
        ImGui_EndTabItem();
    }

    if(ImGui_BeginTabItem(
           m_string_empty_p(game->description) ?
               mdi_information_off_outline " Description###description" :
               mdi_information_outline " Description###description",
           NULL,
           ImGuiTabItemFlags_None)) {
        gui_ui_game_info_text_tab(
            game->description,
            "Either this game doesn't have a description, or the thread is not formatted "
            "properly!");
        ImGui_EndTabItem();
    }

    if(!game->custom && ImGui_BeginTabItem(
                            mdi_tray_arrow_down " Downloads###downloads",
                            NULL,
                            ImGuiTabItemFlags_None)) {
        gui_ui_game_info_downloads(gui, game);
        ImGui_EndTabItem();
    }

    if(ImGui_BeginTabItem(
           m_string_empty_p(game->notes) ? mdi_pencil_plus_outline " Notes###notes" :
                                           mdi_draw_pen " Notes###notes",
           NULL,
           ImGuiTabItemFlags_None)) {
        gui_ui_game_info_notes(gui, game);
        ImGui_EndTabItem();
    }

    if(!game->custom &&
       ImGui_BeginTabItem(
           game_review_list_empty_p(game->reviews) ? mdi_star_off_outline " Reviews###reviews" :
                                                     mdi_star_outline " Reviews###reviews",
           NULL,
           ImGuiTabItemFlags_None)) {
        gui_ui_game_info_reviews(gui, game);
        ImGui_EndTabItem();
    }

    const size_t tags_count = m_bitset_popcount(game->tags);
    if(ImGui_BeginTabItem(
           tags_count > 1  ? mdi_tag_multiple_outline " Tags###tags" :
           tags_count == 1 ? mdi_tag_outline " Tags###tags" :
                             mdi_tag_off_outline " Tags###tags",
           NULL,
           ImGuiTabItemFlags_None)) {
        gui_ui_game_info_tags(gui, game);
        ImGui_EndTabItem();
    }

    if(ImGui_BeginTabItem(
           mdi_timeline_clock_outline " Timeline###timeline",
           NULL,
           ImGuiTabItemFlags_None)) {
        gui_ui_game_info_timeline(gui, game);
        ImGui_EndTabItem();
    }

    if(ImGui_BeginTabItem(
           game->custom ? mdi_puzzle_check_outline " Custom###custom" :
                          mdi_puzzle_remove_outline " Custom###custom",
           NULL,
           ImGuiTabItemFlags_None)) {
        gui_ui_game_info_custom(gui, game);
        ImGui_EndTabItem();
    }

    ImGui_EndTabBar();
}

// Arrows on the sides of the popup and the left and right keys go through the carousel
static game_id_t gui_ui_game_info_carousel(gui_t* gui, gui_game_info_t* info) {
    const size_t count = game_id_array_size(info->carousel);
    if(count < 2 || !gui_ui_is_topmost(gui) || ImGui_IsAnyItemActive()) return info->id;
    size_t index = SIZE_MAX;
    for(size_t i = 0; i < count; i++) {
        if(*game_id_array_get(info->carousel, i) == info->id) {
            index = i;
            break;
        }
    }
    if(index == SIZE_MAX) return info->id;

    const ImVec2 pos = ImGui_GetWindowPos();
    const ImVec2 size = ImGui_GetWindowSize();
    ImGui_PushFont(gui->fonts.big);
    const ImVec2 text_size = ImGui_CalcTextSize(mdi_arrow_left_drop_circle);
    const float32_t offset = gui_ui_size(gui, 10.0f);
    const float32_t y = pos.y + (size.y + text_size.y) / 2.0f;
    const float32_t x1 = pos.x - offset - text_size.x;
    const float32_t x2 = pos.x + size.x + offset;
    ImDrawList* draw_list = ImGui_GetForegroundDrawList();
    const ImU32 color = ImGui_GetColorU32ImVec4(gui->app->settings->style_text_dim);
    ImDrawList_AddText(draw_list, (ImVec2){x1, y}, color, mdi_arrow_left_drop_circle);
    ImDrawList_AddText(draw_list, (ImVec2){x2, y}, color, mdi_arrow_right_drop_circle);
    ImGui_PopFont();

    const ImVec2 mouse = ImGui_GetMousePos();
    const bool clicked = ImGui_IsMouseClicked(ImGuiMouseButton_Left);
    const bool y_ok = y <= mouse.y && mouse.y <= y + text_size.y;
    const bool clicked_left = clicked && y_ok && x1 <= mouse.x && mouse.x <= x1 + text_size.x;
    const bool clicked_right = clicked && y_ok && x2 <= mouse.x && mouse.x <= x2 + text_size.x;
    if(ImGui_IsKeyPressed(ImGuiKey_LeftArrow) || clicked_left) {
        index = index == 0 ? count - 1 : index - 1;
    } else if(ImGui_IsKeyPressed(ImGuiKey_RightArrow) || clicked_right) {
        index = index == count - 1 ? 0 : index + 1;
    } else {
        return info->id;
    }
    return *game_id_array_get(info->carousel, index);
}

static void gui_ui_game_info_image_picked(gui_t* gui, const char* path, int32_t button, void* ctx) {
    UNUSED(button);
    game_t* const* game = game_ptr_dict_get(gui->app->games, (game_id_t)(intptr_t)ctx);
    if(path == NULL || game == NULL) return;
    plat_path_t* file = plat_path_init(path);
    m_bstring_t data;
    m_bstring_init(data);
    if(plat_path_read_bytes(file, data) && m_bstring_size(data) > 0) {
        m_string_set_cstr((*game)->image_url, "custom");
        app_game_changed(gui->app, *game, DB_GAMES_COLUMN_image_url);
        app_game_set_cover(
            gui->app,
            *game,
            m_bstring_view(data, 0, m_bstring_size(data)),
            m_bstring_size(data));
    }
    m_bstring_clear(data);
    plat_path_free(file);
}

static void gui_ui_game_info_image_context(gui_t* gui, game_t* game) {
    if(!ImGui_BeginPopupContextItemEx("###image_context", ImGuiPopupFlags_MouseButtonRight))
        return;
    if(ImGui_Selectable(mdi_folder_open_outline " Set custom image")) {
        m_string_t title;
        m_string_init_printf(title, "Select or drop image for %s", m_string_get_cstr(game->name));
        gui_ui_file_picker_open(
            gui,
            &(gui_file_picker_params_t){
                .title = m_string_get_cstr(title),
                .callback = gui_ui_game_info_image_picked,
                .ctx = (void*)(intptr_t)game->id,
            });
        m_string_clear(title);
    }
    if(ImGui_Selectable(mdi_trash_can_outline " Reset image")) {
        app_game_set_cover(gui->app, game, NULL, 0);
    }
    ImGui_EndPopup();
}

static float32_t gui_ui_map_range(
    float32_t value,
    float32_t in_min,
    float32_t in_max,
    float32_t out_min,
    float32_t out_max) {
    return out_min + (value - in_min) * (out_max - out_min) / (in_max - in_min);
}

// Magnifier following the mouse like Python, past the image's edges it's black
static void gui_ui_game_info_image_zoom(
    gui_t* gui,
    game_t* game,
    ImVec2 image_pos,
    ImVec2 size,
    float32_t rounding) {
    settings_t* settings = gui->app->settings;
    // Plain wheel still scrolls the popup
    if(gui->io->KeyShift || gui->io->KeyAlt) {
        ImGui_SetItemKeyOwner(ImGuiKey_MouseWheelY);
        ImGui_SetItemKeyOwner(ImGuiKey_MouseWheelX);
        // Some systems turn shift and the wheel into horizontal scrolling
        const float32_t wheel = gui->io->MouseWheel != 0.0f ? gui->io->MouseWheel :
                                                              gui->io->MouseWheelH;
        gui_ui_image_zoom_wheel(gui, wheel, gui->io->KeyShift, gui->io->KeyAlt);
    }
    ImVec2 image_size;
    float32_t loaded;
    SDL_GPUTexture* texture = gui_images_texture(gui, game->id, &image_size, &loaded);
    if(texture == NULL) return;
    const ImVec2 display = gui->io->DisplaySize;
    const float32_t out_size = MIN(display.x, display.y) * (float32_t)settings->zoom_area / 100.0f;
    const float32_t in_size = out_size / settings->zoom_times;
    const ImVec2 mouse = gui->io->MousePos;
    const float32_t off_x = gui_ui_map_range(in_size, 0.0f, size.x, 0.0f, 1.0f) / 2.0f;
    const float32_t off_y = gui_ui_map_range(in_size, 0.0f, size.y, 0.0f, 1.0f) / 2.0f;
    const float32_t x = gui_ui_map_range(mouse.x, image_pos.x, image_pos.x + size.x, 0.0f, 1.0f);
    const float32_t y = gui_ui_map_range(mouse.y, image_pos.y, image_pos.y + size.y, 0.0f, 1.0f);
    ImGui_SetNextWindowPosEx(mouse, ImGuiCond_Always, (ImVec2){0.5f, 0.5f});
    ImGui_BeginTooltip();
    ImDrawList* draw_list = ImGui_GetWindowDrawList();
    ImVec2 min = ImGui_GetCursorScreenPos();
    ImVec2 max = {min.x + out_size, min.y + out_size};
    ImDrawList_AddRectFilledEx(draw_list, min, max, IM_COL32_BLACK, rounding, ImDrawFlags_None);
    ImVec2 uv_min = {x - off_x, y - off_y};
    ImVec2 uv_max = {x + off_x, y + off_y};
    ImDrawFlags flags = ImDrawFlags_RoundCornersAll;
    if(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, loaded)) {
        ImDrawList_AddImageRounded(
            draw_list,
            (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)texture},
            min,
            max,
            uv_min,
            uv_max,
            IM_COL32_WHITE,
            rounding,
            flags);
    }
    ImGui_Dummy((ImVec2){out_size, out_size});
    ImGui_EndTooltip();
}

// Whole cover at its aspect ratio, up to a part of the popup's height. True when clicked.
static bool gui_ui_game_info_image(gui_t* gui, game_t* game) {
    const ImVec2 avail = ImGui_GetContentRegionAvail();
    const float32_t rounding = gui_ui_size(gui, gui->app->settings->style_corner_radius);
    const float32_t out_height = MAX(
        MIN(avail.y, gui_ui_size(gui, 690.0f)) * gui_ui_size(gui, 0.4f),
        1.0f);
    const float32_t out_width = gui_ui_game_info_width(gui);
    ImVec2 size = {out_width, out_height};
    ImVec2 image_size;
    if(gui_ui_game_image_size(gui, game, &image_size)) {
        const float32_t aspect = image_size.y / image_size.x;
        if(aspect > out_height / out_width) {
            size = (ImVec2){out_height / aspect, out_height};
        } else {
            size = (ImVec2){out_width, out_width * aspect};
        }
    }
    const ImVec2 pos = ImGui_GetCursorPos();
    ImGui_SetCursorPos(
        (ImVec2){pos.x + (out_width - size.x) / 2.0f, pos.y + (out_height - size.y) / 2.0f});
    const ImVec2 image_pos = ImGui_GetCursorScreenPos();
    gui_ui_game_image(gui, game, size, rounding, ImDrawFlags_RoundCornersAll);
    const bool clicked = ImGui_IsItemClicked();
    if(!clicked && ImGui_IsItemHovered(ImGuiHoveredFlags_None) &&
       gui->app->settings->zoom_enabled) {
        gui_ui_game_info_image_zoom(gui, game, image_pos, size, rounding);
    }
    gui_ui_game_info_image_context(gui, game);
    ImGui_SetCursorPos((ImVec2){pos.x, pos.y + out_height});
    ImGui_Spacing();
    return clicked;
}

// Python's resizing by dragging the gallery's scrollbar down, the height while dragging
static float32_t gui_ui_game_info_previews_height(gui_t* gui) {
    float32_t height = gui_ui_size(gui, (float32_t)gui->app->settings->previews_height);
    if(!gui->ui_state.previews_grabbing_scrollbar) return height;
    const ImVec2 drag = ImGui_GetMouseDragDelta(ImGuiMouseButton_Left, -1.0f);
    if(gui->ui_state.previews_resizing || ABS(drag.y) > gui_ui_size(gui, 20.0f)) {
        gui->ui_state.previews_resizing = true;
        height = CLAMP(height + drag.y, gui_ui_size(gui, 20.0f), gui_ui_size(gui, 500.0f));
    } else if(ABS(drag.x) > gui_ui_size(gui, 10.0f)) {
        gui->ui_state.previews_grabbing_scrollbar = false;
    }
    return height;
}

static void gui_ui_game_info_previews_resize(gui_t* gui, float32_t height) {
    const ImVec2 mouse = gui->io->MousePos;
    const ImVec2 min = ImGui_GetItemRectMin();
    const ImVec2 max = ImGui_GetItemRectMax();
    const bool on_scrollbar = min.x < mouse.x && mouse.x < max.x &&
                              max.y - gui->style->ScrollbarSize < mouse.y && mouse.y < max.y;
    if(!gui->ui_state.previews_grabbing_scrollbar && !on_scrollbar) return;
    if(ImGui_IsMouseClicked(ImGuiMouseButton_Left)) {
        gui->ui_state.previews_grabbing_scrollbar = true;
    }
    if(ImGui_IsMouseReleased(ImGuiMouseButton_Left)) {
        gui->ui_state.previews_grabbing_scrollbar = false;
        if(gui->ui_state.previews_resizing) {
            settings_t* settings = gui->app->settings;
            settings->previews_height = (int32_t)(height / settings->interface_scaling);
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_previews_height);
            gui->ui_state.previews_resizing = false;
        }
    }
}

// One in the gallery, true when clicked without dragging
// Wider ones are capped to 16:9 so they don't take a whole screen
static ImVec2 gui_ui_game_info_preview_size(ImVec2 image_size, float32_t height) {
    return (ImVec2){height * MIN(image_size.x / image_size.y, 16.0f / 9.0f), height};
}

static bool gui_ui_game_info_preview(
    gui_t* gui,
    game_t* game,
    size_t index,
    bool cover_loaded,
    float32_t height) {
    const app_preview_t* item = *app_preview_ptr_array_cget(
        app_game_previews(gui->app, game->id)->items,
        index);
    gui_image_status_t status = GUI_IMAGE_LOADING;
    const char* error = m_string_get_cstr(item->error);
    SDL_GPUTexture* texture = NULL;
    // Most are 16:9, so until it's loaded
    ImVec2 image_size = {16.0f, 9.0f};
    float32_t loaded = 1.0f;
    if(error[0] != '\0') {
        status = GUI_IMAGE_ERROR;
    } else if(cover_loaded && !m_string_empty_p(item->file)) {
        texture = gui_images_texture_preview(gui, game->id, index, &image_size, &loaded);
        // Only once the cover started loading, so it comes first, and once scrolled to
        if(gui_ui_image_near(gui, gui_ui_game_info_preview_size(image_size, height))) {
            status = gui_images_use_preview(gui, game->id, index, &error);
        }
    }
    const ImVec2 size = gui_ui_game_info_preview_size(image_size, height);
    const ImVec2 pos = ImGui_GetCursorPos();
    const float32_t rounding = gui_ui_size(gui, gui->app->settings->style_corner_radius);
    if(texture != NULL) {
        ImVec2 min = ImGui_GetCursorScreenPos();
        ImVec2 max = {min.x + size.x, min.y + size.y};
        ImVec2 uv_min;
        ImVec2 uv_max;
        // Wider than 16:9 is centered vertically
        gui_ui_image_crop(image_size, size, true, &min, &max, &uv_min, &uv_max);
        // Filled in from the top while it's uploaded
        if(loaded < 1.0f) {
            ImGui_SetCursorScreenPos(min);
            gui_ui_image_placeholder(
                (ImVec2){max.x - min.x, max.y - min.y},
                rounding,
                ImDrawFlags_RoundCornersAll);
        }
        ImDrawFlags flags = ImDrawFlags_RoundCornersAll;
        if(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, loaded)) {
            ImDrawList_AddImageRounded(
                ImGui_GetWindowDrawList(),
                (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)texture},
                min,
                max,
                uv_min,
                uv_max,
                IM_COL32_WHITE,
                rounding,
                flags);
        }
    } else if(status == GUI_IMAGE_ERROR || status == GUI_IMAGE_MISSING) {
        gui_ui_image_error(gui, "Image error!", error[0] != '\0' ? error : "Unknown error", size);
    } else {
        gui_ui_image_placeholder(size, rounding, ImDrawFlags_RoundCornersAll);
    }
    ImGui_SetCursorPos(pos);
    ImGui_PushIDInt((int32_t)index);
    ImGui_InvisibleButton("###game_preview", size, ImGuiButtonFlags_None);
    ImGui_PopID();

    bool clicked = false;
    if(ImGui_IsItemActive()) {
        const float32_t drag = ImGui_GetMouseDragDelta(
                                   ImGuiMouseButton_Left,
                                   gui->ui_state.previews_dragging ? 0.0f : -1.0f)
                                   .x;
        if(drag != 0.0f) {
            gui->ui_state.previews_dragging = true;
            // Twice as fast as the mouse doesn't feel natural, but it would be too much dragging
            ImGui_SetScrollX(ImGui_GetScrollX() - drag * 2.0f);
            ImGui_ResetMouseDragDelta();
        }
    } else if(ImGui_IsItemDeactivated()) {
        clicked = !gui->ui_state.previews_dragging;
        gui->ui_state.previews_dragging = false;
    }
    return clicked;
}

// Python's gallery under the cover, the index of the clicked one + 1, 0 if none
static size_t gui_ui_game_info_previews(gui_t* gui, game_t* game) {
    app_t* app = gui->app;
    if(!app->settings->previews_enabled) return 0;
    // Also after a refresh changed them
    app_previews_load(app, game);
    if(m_string_list_empty_p(game->previews_urls)) return 0;
    const app_previews_t* previews = app_game_previews(app, game->id);
    const size_t count = app_preview_ptr_array_size(previews->items);

    m_string_t text;
    m_string_init_printf(
        text,
        "Previews (%zu/%zu)",
        count,
        m_string_list_size(game->previews_urls));
    const size_t downloads = app->images_previews_downloads +
                             app_image_download_ptr_array_size(app->refresh.downloads);
    ImGui_TextUnformatted(m_string_get_cstr(text));
    if(previews->loading && downloads > 0) {
        ImGui_SameLine();
        const float32_t size = ImGui_GetTextLineHeight();
        const ImVec2 pos = ImGui_GetCursorScreenPos();
        ImGui_Dummy((ImVec2){size, size});
        gui_ui_spinner(
            gui,
            (ImVec2){pos.x + size / 2.0f, pos.y + size / 2.0f},
            size * 0.4f,
            ImGui_GetColorU32(ImGuiCol_ButtonHovered));
        ImGui_SameLine();
        m_string_printf(text, "Downloading %zu image%s...", downloads, downloads != 1 ? "s" : "");
        ImGui_TextUnformatted(m_string_get_cstr(text));
    }
    m_string_clear(text);

    const float32_t height = gui_ui_game_info_previews_height(gui);
    // A child of its own, so it scrolls horizontally
    ImGui_BeginChild(
        "###game_previews_gallery",
        (ImVec2){gui_ui_game_info_width(gui), height + 2.0f * gui->style->WindowPadding.y},
        ImGuiChildFlags_None,
        ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysHorizontalScrollbar |
            ImGuiWindowFlags_NoScrollbar);
    const bool cover_loaded = gui_images_use(gui, game->id, NULL) != GUI_IMAGE_LOADING;
    size_t clicked = 0;
    for(size_t i = 0; i < count; i++) {
        if(i > 0) {
            ImGui_SameLine();
        }
        if(gui_ui_game_info_preview(gui, game, i, cover_loaded, height)) {
            clicked = i + 1;
        }
    }
    ImGui_EndChild();
    gui_ui_game_info_previews_resize(gui, height);
    return clicked;
}

static void gui_ui_game_info_viewer_cycle(gui_t* gui, int32_t diff, size_t count) {
    gui->ui_state.viewer_index = (size_t)((int64_t)gui->ui_state.viewer_index + (int64_t)count +
                                          diff) %
                                 count;
    gui->ui_state.viewer_zoom = 1.0f;
}

// Horizontal scrolling goes through them, vertical zooms, like Python. Each wheel notch goes to the
// next one, while touchpads go once per swipe, which ends when they stop for a moment, instead of
// once for each of their many small scrolls.
static void gui_ui_game_info_viewer_wheel(gui_t* gui, size_t count) {
    const plat_time_ms_t now = plat_time_get_mono_ms();
    if(now - gui->ui_state.viewer_swipe_time > GAME_INFO_SWIPE_END_MS) {
        gui->ui_state.viewer_swiped = false;
    }
    float32_t wheel_h = gui->io->MouseWheelH;
    if(wheel_h == 0.0f && gui->io->KeyShift) {
        wheel_h = gui->io->MouseWheel;
    }
    if(wheel_h != 0.0f) {
        if(!gui->window_state.wheel_fractional || !gui->ui_state.viewer_swiped) {
            gui_ui_game_info_viewer_cycle(gui, wheel_h > 0.0f ? -1 : +1, count);
            gui->ui_state.viewer_swiped = gui->window_state.wheel_fractional;
        }
        gui->ui_state.viewer_swipe_time = now;
        // One at a time with smooth scrolling too
        gui->window_state.scroll_energy = (ImVec2){0.0f, 0.0f};
    } else if(gui->io->MouseWheel != 0.0f) {
        gui->ui_state.viewer_zoom = MAX(
            gui->ui_state.viewer_zoom + gui->io->MouseWheel / 2.5f,
            1.0f);
    }
}

// Fitted to the screen and zoomed towards the mouse like Python, past the image's edges it's empty
static void gui_ui_game_info_viewer_image(
    gui_t* gui,
    SDL_GPUTexture* texture,
    ImVec2 image_size,
    float32_t loaded) {
    const ImVec2 size = gui->io->DisplaySize;
    const float32_t ratio = size.x / size.y;
    const float32_t image_ratio = image_size.x / image_size.y;
    ImVec2 uv_min = {0.0f, 0.0f};
    ImVec2 uv_max = {1.0f, 1.0f};
    if(image_ratio >= ratio) {
        const float32_t span = image_ratio / ratio;
        uv_min.y = 0.5f - span / 2.0f;
        uv_max.y = 0.5f + span / 2.0f;
    } else {
        const float32_t span = ratio / image_ratio;
        uv_min.x = 0.5f - span / 2.0f;
        uv_max.x = 0.5f + span / 2.0f;
    }
    const float32_t zoom = gui->ui_state.viewer_zoom;
    const ImVec2 mouse = gui->io->MousePos;
    const float32_t off_x = mouse.x / size.x * (zoom - 1.0f);
    const float32_t off_y = mouse.y / size.y * (zoom - 1.0f);
    uv_min = (ImVec2){(uv_min.x + off_x) / zoom, (uv_min.y + off_y) / zoom};
    uv_max = (ImVec2){(uv_max.x + off_x) / zoom, (uv_max.y + off_y) / zoom};
    ImVec2 min = {0.0f, 0.0f};
    ImVec2 max = size;
    ImDrawFlags flags = ImDrawFlags_RoundCornersNone;
    if(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, loaded)) {
        ImDrawList_AddImageEx(
            ImGui_GetWindowDrawList(),
            (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)texture},
            min,
            max,
            uv_min,
            uv_max,
            IM_COL32_WHITE);
    }
    ImGui_Dummy(size);
}

// The cover or a preview, nothing while it's loading
static void gui_ui_game_info_viewer_current(gui_t* gui, game_t* game) {
    const ImVec2 size = gui->io->DisplaySize;
    const size_t index = gui->ui_state.viewer_index;
    ImVec2 image_size;
    float32_t loaded = 1.0f;
    SDL_GPUTexture* texture = NULL;
    if(index == 0) {
        const gui_image_status_t status = gui_images_use(gui, game->id, NULL);
        texture = gui_images_texture(gui, game->id, &image_size, &loaded);
        if(texture == NULL && status != GUI_IMAGE_LOADING) {
            // Says why it's missing
            gui_ui_game_image(gui, game, size, 0.0f, ImDrawFlags_RoundCornersNone);
            return;
        }
    } else {
        const app_preview_t* item = *app_preview_ptr_array_cget(
            app_game_previews(gui->app, game->id)->items,
            index - 1);
        const char* error = m_string_get_cstr(item->error);
        if(error[0] == '\0' && !m_string_empty_p(item->file)) {
            gui_images_use_preview(gui, game->id, index - 1, &error);
            texture = gui_images_texture_preview(gui, game->id, index - 1, &image_size, &loaded);
        }
        if(texture == NULL && error[0] != '\0') {
            gui_ui_image_error(gui, "Image error!", error, size);
        }
    }
    if(texture != NULL) {
        gui_ui_game_info_viewer_image(gui, texture, image_size, loaded);
    } else {
        ImGui_Dummy(size);
    }
}

// The ones before and after with preload nearby, so they show right away when cycled to
static void gui_ui_game_info_viewer_preload(gui_t* gui, game_t* game, size_t count) {
    if(!gui->app->settings->preload_nearby_images || count < 2) return;
    const size_t index = gui->ui_state.viewer_index;
    const size_t nearby[] = {(index + 1) % count, (index + count - 1) % count};
    for(size_t i = 0; i < ARRAY_LEN(nearby); i++) {
        if(nearby[i] == 0) {
            gui_images_use(gui, game->id, NULL);
            continue;
        }
        const app_preview_t* item = *app_preview_ptr_array_cget(
            app_game_previews(gui->app, game->id)->items,
            nearby[i] - 1);
        if(m_string_empty_p(item->error) && !m_string_empty_p(item->file)) {
            gui_images_use_preview(gui, game->id, nearby[i] - 1, NULL);
        }
    }
}

// Clickable arrows on the sides and the counter at the bottom, like Python. True if an arrow was
// clicked.
static bool gui_ui_game_info_viewer_nav(gui_t* gui, size_t count) {
    const ImVec2 size = gui->io->DisplaySize;
    ImDrawList* draw_list = ImGui_GetWindowDrawList();
    const ImVec2 mouse = gui->io->MousePos;
    // The click that opened it from the cover must not also hit an arrow
    const bool clicked = ImGui_IsMouseClicked(ImGuiMouseButton_Left) && !ImGui_IsWindowAppearing();
    const float32_t margin = gui_ui_size(gui, 20.0f);

    // Same look as the carousel arrows of the info popup
    ImGui_PushFont(gui->fonts.big);
    const ImVec2 arrow_size = ImGui_CalcTextSize(mdi_arrow_left_drop_circle);
    const float32_t y = (size.y - arrow_size.y) / 2.0f;
    const ImU32 dim = ImGui_GetColorU32ImVec4(gui->app->settings->style_text_dim);
    const struct {
        int32_t diff;
        const char* icon;
        float32_t x;
    } arrows[] = {
        {-1, mdi_arrow_left_drop_circle, margin},
        {+1, mdi_arrow_right_drop_circle, size.x - margin - arrow_size.x},
    };
    bool nav_clicked = false;
    for(size_t i = 0; i < ARRAY_LEN(arrows); i++) {
        ImDrawList_AddText(draw_list, (ImVec2){arrows[i].x, y}, dim, arrows[i].icon);
        const bool hovered = arrows[i].x <= mouse.x && mouse.x <= arrows[i].x + arrow_size.x &&
                             y <= mouse.y && mouse.y <= y + arrow_size.y;
        if(hovered && clicked) {
            nav_clicked = true;
            gui_ui_game_info_viewer_cycle(gui, arrows[i].diff, count);
        }
    }
    ImGui_PopFont();

    ImGui_PushFont(gui->fonts.bold);
    char counter[48];
    snprintf(counter, sizeof(counter), "%zu / %zu", gui->ui_state.viewer_index + 1, count);
    const ImVec2 counter_size = ImGui_CalcTextSize(counter);
    const float32_t padding = gui_ui_size(gui, 8.0f);
    const ImVec2 pos = {(size.x - counter_size.x) / 2.0f, size.y - margin - counter_size.y};
    ImDrawList_AddRectFilledEx(
        draw_list,
        (ImVec2){pos.x - padding * 1.5f, pos.y - padding},
        (ImVec2){pos.x + counter_size.x + padding * 1.5f, pos.y + counter_size.y + padding},
        IM_COL32(0, 0, 0, 128),
        counter_size.y / 2.0f + padding,
        ImDrawFlags_None);
    ImDrawList_AddText(
        draw_list,
        pos,
        ImGui_GetColorU32ImVec4(gui->app->settings->style_text),
        counter);
    ImGui_PopFont();
    return nav_clicked;
}

// Python's fullscreen viewer of the cover and previews, opened by clicking them or with space
static void gui_ui_game_info_viewer(gui_t* gui, game_t* game, size_t open) {
    bool start = open > 0;
    if(start) {
        gui->ui_state.viewer_index = open - 1;
    }
    const bool is_open = ImGui_IsPopupOpen(GAME_INFO_VIEWER_ID, ImGuiPopupFlags_None);
    // Closed by ImGui, like with escape through keyboard navigation
    if(gui->ui_state.viewer_open && !is_open) {
        gui->ui_state.popup_keep_weak = true;
    }
    gui->ui_state.viewer_open = is_open;
    if(!is_open && ImGui_IsKeyPressedEx(ImGuiKey_Space, false) && gui_ui_is_topmost(gui) &&
       !ImGui_IsAnyItemActive()) {
        start = true;
        gui->ui_state.viewer_index = 0;
    }
    if(start) {
        gui->ui_state.viewer_zoom = 1.0f;
        ImGui_OpenPopup(GAME_INFO_VIEWER_ID, ImGuiPopupFlags_None);
    }
    if(!ImGui_IsPopupOpen(GAME_INFO_VIEWER_ID, ImGuiPopupFlags_None)) return;

    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(gui->io->DisplaySize, ImGuiCond_Always);
    ImGui_SetNextWindowBgAlpha(0.75f);
    ImGui_PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
    ImGui_PushStyleVarImVec2(ImGuiStyleVar_WindowPadding, (ImVec2){0.0f, 0.0f});
    if(ImGui_BeginPopup(
           GAME_INFO_VIEWER_ID,
           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        gui->ui_state.viewer_open = true;
        const app_previews_t* previews = app_game_previews(gui->app, game->id);
        const size_t count = 1 +
                             (previews != NULL ? app_preview_ptr_array_size(previews->items) : 0);
        gui->ui_state.viewer_index = MIN(gui->ui_state.viewer_index, count - 1);
        bool close = false;
        if(gui_ui_is_topmost(gui) && !ImGui_IsAnyItemActive()) {
            if(ImGui_IsKeyPressed(ImGuiKey_LeftArrow)) {
                gui_ui_game_info_viewer_cycle(gui, -1, count);
            }
            if(ImGui_IsKeyPressed(ImGuiKey_RightArrow)) {
                gui_ui_game_info_viewer_cycle(gui, +1, count);
            }
            close = ImGui_IsKeyPressedEx(ImGuiKey_Escape, false) ||
                    (ImGui_IsKeyPressedEx(ImGuiKey_Space, false) && !start);
        }
        if(!ImGui_IsWindowAppearing() && ImGui_IsWindowHovered(ImGuiHoveredFlags_None)) {
            gui_ui_game_info_viewer_wheel(gui, count);
        }
        ImGui_SetCursorScreenPos((ImVec2){0.0f, 0.0f});
        gui_ui_game_info_viewer_current(gui, game);
        const bool image_clicked = ImGui_IsItemClicked();
        gui_ui_game_info_viewer_preload(gui, game, count);
        const bool nav_clicked = count > 1 && gui_ui_game_info_viewer_nav(gui, count);
        if(close || (image_clicked && !nav_clicked)) {
            ImGui_CloseCurrentPopup();
            gui->ui_state.viewer_open = false;
            gui->ui_state.popup_keep_weak = true;
        }
        ImGui_EndPopup();
    }
    ImGui_PopStyleVarEx(2);
}

static bool gui_ui_game_info_content(gui_t* gui, void* ctx) {
    gui_game_info_t* info = ctx;
    game_t* const* found = game_ptr_dict_get(gui->app->games, info->id);
    if(found == NULL) return true;
    game_t* game = *found;
    gui_ui_popup_set_title(gui, GAME_INFO_POPUP_ID, m_string_get_cstr(game->name));
    ImGui_PushIDInt(game->id);

    ImGui_IndentEx(gui->style->ScrollbarSize);
    size_t viewer = gui_ui_game_info_image(gui, game) ? 1 : 0;
    const size_t preview = gui_ui_game_info_previews(gui, game);
    if(preview > 0) {
        viewer = preview + 1;
    }
    gui_ui_game_info_viewer(gui, game, viewer);
    ImGui_PushTextWrapPos(ImGui_GetCursorPosX() + gui_ui_game_info_width(gui));

    ImGui_PushFont(gui->fonts.big);
    gui_ui_game_name(gui, game);
    ImGui_PopFont();

    gui_ui_game_info_buttons(gui, game);
    gui_ui_game_info_details(gui, game);
    ImGui_Spacing();
    ImGui_Spacing();
    gui_ui_game_info_tabs(gui, game);

    ImGui_PopTextWrapPos();
    ImGui_UnindentEx(gui->style->ScrollbarSize);
    ImGui_PopID();

    // Converting between custom and F95zone changes the id
    info->id = game->id;
    // Switched in place, so the popup doesn't close and reopen
    info->id = gui_ui_game_info_carousel(gui, info);
    if(info->id != game->id) {
        app_previews_unload(gui->app, game->id);
    }
    return false;
}

void gui_ui_game_info_open(gui_t* gui, game_t* game, game_ptr_array_ptr carousel) {
    gui_game_info_t* info = malloc(sizeof(gui_game_info_t));
    info->app = gui->app;
    info->id = game->id;
    game_id_array_init(info->carousel);
    if(carousel != NULL) {
        for each(game_ptr*, it, game_ptr_array_t, carousel) {
            game_id_array_push_back(info->carousel, (*it)->id);
        }
    }
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = m_string_get_cstr(game->name),
            .id = GAME_INFO_POPUP_ID,
            .content = gui_ui_game_info_content,
            .ctx = info,
            .ctx_free = gui_ui_game_info_free,
            .closable = true,
            .weak = true,
            // Like Python, also keeps the cover the same height
            .full_height = true,
            .width = gui_ui_game_info_window_width,
        });
}
