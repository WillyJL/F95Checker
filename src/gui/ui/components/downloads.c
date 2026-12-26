#include "../_ui.h"

#include "downloads/downloads.h"

#define GUI_DDL_ID "ddl"

// Python's draw_game_downloads_header(), the icon of each column with its name on hover
static void gui_ui_downloads_header_item(
    gui_t* gui,
    const char* icon,
    const char* name,
    const char* text) {
    ImGui_TextDisabled("%s", icon);
    if(ImGui_IsItemHovered(ImGuiHoveredFlags_None)) {
        ImGui_SetTooltip("%s", name);
    }
    ImGui_SameLine();
    ImGui_TextUnformatted(text);
    ImGui_SameLineEx(0.0f, 3.0f * gui->style->ItemSpacing.x);
}

void gui_ui_game_downloads_header(gui_t* gui, const game_t* game) {
    m_string_t updated;
    m_string_init(updated);
    gui_ui_datestamp_format(gui, game->last_updated, "Unknown", updated);
    gui_ui_downloads_header_item(gui, mdi_gamepad_variant, "Name", m_string_get_cstr(game->name));
    gui_ui_downloads_header_item(
        gui,
        mdi_star_shooting,
        "Version",
        m_string_get_cstr(game->version));
    gui_ui_downloads_header_item(gui, mdi_update, "Last Updated", m_string_get_cstr(updated));
    gui_ui_downloads_header_item(gui, mdi_account, "Developer", m_string_get_cstr(game->developer));
    ImGui_NewLine();
    ImGui_Spacing();
    ImGui_Spacing();
    m_string_clear(updated);
}

static void gui_ui_ddl_copied(app_t* app, void* ctx, const char* url, const cookie_dict_t cookies) {
    UNUSED(app);
    UNUSED(ctx);
    UNUSED(cookies);
    if(url != NULL) ImGui_SetClipboardText(url);
}

// Highlights the whole row on hover like Python
static void gui_ui_ddl_row_highlight(gui_t* gui) {
    ImGui_SameLine();
    ImGui_SetCursorPosY(ImGui_GetCursorPosY() - gui->style->FramePadding.y);
    ImGui_SelectableEx(
        "",
        false,
        ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_NoAutoClosePopups,
        (ImVec2){0.0f, ImGui_GetFrameHeight()});
}

static void gui_ui_ddl_file(gui_t* gui, const game_t* game, const f95zone_ddl_file_t* file) {
    app_t* app = gui->app;
    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_Dummy((ImVec2){0.0f, 0.0f});
    ImGui_SameLineEx(0.0f, gui->style->ItemSpacing.x / 2.0f);
    if(m_string_empty_p((*file)->id)) {
        ImGui_BeginDisabled(true);
        ImGui_Button(mdi_open_in_new);
        ImGui_SameLine();
        ImGui_Button(mdi_content_copy);
        ImGui_SameLine();
        ImGui_Button(mdi_download_multiple);
        ImGui_TableNextColumn();
        ImGui_Text(
            "%s: %s",
            m_string_get_cstr((*file)->title),
            m_string_get_cstr((*file)->filename));
        ImGui_TableNextColumn();
        ImGui_TextUnformatted("N/A");
        ImGui_TableNextColumn();
        ImGui_TextUnformatted("N/A");
        ImGui_EndDisabled();
        return;
    }

    if(ImGui_Button(mdi_open_in_new)) {
        app_ddl_open(app, file);
    }
    gui_ui_hover_text(gui, "Open download link in browser", NULL, false);
    ImGui_SameLine();
    if(ImGui_Button(mdi_content_copy)) {
        app_ddl_link(app, file, gui_ui_ddl_copied, NULL);
    }
    gui_ui_hover_text(gui, "Copy download link to clipboard", NULL, false);
    ImGui_SameLine();
    m_string_t id;
    m_string_init(id);
    app_ddl_download_id(game->id, file, id);
    const bool downloading = app_download_find(app, m_string_get_cstr(id)) != NULL;
    m_string_clear(id);
    ImGui_BeginDisabled(downloading);
    if(ImGui_Button(mdi_download_multiple)) {
        app_ddl_download(app, game, file);
    }
    ImGui_EndDisabled();
    gui_ui_hover_text(
        gui,
        downloading ? "This file is currently downloading in F95Checker.\n"
                      "You can find it in the sidebar, below the settings." :
                      "Start downloading in F95Checker",
        NULL,
        false);

    ImGui_TableNextColumn();
    ImGui_TextUnformatted(m_string_get_cstr((*file)->title));
    ImGui_SameLine();
    gui_ui_hover_text(gui, m_string_get_cstr((*file)->filename), "(?)", false);
    ImGui_TableNextColumn();
    m_string_t text;
    m_string_init(text);
    downloads_size_format((float64_t)(*file)->size, true, text);
    ImGui_TextUnformatted(m_string_get_cstr(text));
    ImGui_TableNextColumn();
    gui_ui_datestamp_format(gui, (*file)->date, "N/A", text);
    ImGui_PushFont(gui->fonts.mono);
    ImGui_TextUnformatted(m_string_get_cstr(text));
    ImGui_PopFont();
    m_string_clear(text);
    gui_ui_ddl_row_highlight(gui);
}

static void gui_ui_ddl_section(
    gui_t* gui,
    const game_t* game,
    const f95zone_ddl_section_t* section) {
    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_Spacing();
    // Drawn over a selectable so the name doesn't stretch the first column
    ImGui_PushFont(gui->fonts.bold);
    const ImVec2 pos = ImGui_GetCursorScreenPos();
    ImGui_SelectableEx(
        "###section",
        false,
        ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_NoAutoClosePopups,
        (ImVec2){0.0f, 0.0f});
    ImDrawList_AddText(
        ImGui_GetWindowDrawList(),
        pos,
        ImGui_GetColorU32ImVec4((ImVec4){1.0f, 1.0f, 1.0f, 1.0f}),
        m_string_get_cstr((*section)->name));
    ImGui_PopFont();
    int32_t i = 0;
    for each(const f95zone_ddl_file_t*, file, f95zone_ddl_file_array_t, (*section)->files) {
        ImGui_PushIDInt(i++);
        gui_ui_ddl_file(gui, game, file);
        ImGui_PopID();
    }
    ImGui_Spacing();
    ImGui_Spacing();
}

// Like Python's open_ddl_popup()
static bool gui_ui_ddl_content(gui_t* gui, void* ctx) {
    app_t* app = gui->app;
    game_t* const* game = game_ptr_dict_get(app->games, (game_id_t)(intptr_t)ctx);
    if(game == NULL) return true;
    gui_ui_game_downloads_header(gui, *game);

    const app_ddl_state_t state = app_ddl_state(app);
    if(state != APP_DDL_DONE) {
        ImGui_Text("Loading DDL file list for '%s'...", m_string_get_cstr((*game)->name));
        ImGui_TextUnformatted("Status:");
        ImGui_SameLine();
        switch(state) {
        case APP_DDL_NONE:
        case APP_DDL_LOADING:
        case APP_DDL_DONE:
            ImGui_TextUnformatted("Loading...");
            break;
        case APP_DDL_MESSAGE:
            ImGui_TextUnformatted(app_ddl_message(app));
            break;
        case APP_DDL_FAILED:
            ImGui_TextUnformatted("Failed!");
            break;
        case APP_DDL_CLOSED:
            return true;
        }
        return false;
    }
    const f95zone_ddl_section_array_t* sections = app_ddl_sections(app);
    if(f95zone_ddl_section_array_empty_p(*sections)) {
        ImGui_TextUnformatted("No DDL available for this item!");
        return false;
    }
    if(!ImGui_BeginTable(
           "###ddl_results",
           4,
           ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_NoClip)) {
        return false;
    }
    ImGui_TableSetupColumnEx(
        "",
        ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoClip,
        0.0f,
        0);
    ImGui_TableSetupColumnEx("", ImGuiTableColumnFlags_WidthStretch, 0.0f, 0);
    int32_t i = 0;
    for each(const f95zone_ddl_section_t*, section, f95zone_ddl_section_array_t, *sections) {
        ImGui_PushIDInt(i++);
        gui_ui_ddl_section(gui, *game, section);
        ImGui_PopID();
    }
    ImGui_EndTable();
    return false;
}

void gui_ui_ddl_open(gui_t* gui, game_t* game) {
    static const gui_popup_button_t ok = {.text = mdi_check " Ok"};
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "F95zone Donor DDL",
            .id = GUI_DDL_ID,
            .content = gui_ui_ddl_content,
            .ctx = (void*)(intptr_t)game->id,
            .buttons = &ok,
            .buttons_count = 1,
            .footer = "Thanks for supporting F95zone!",
            .closable = true,
            .weak = true,
        });
    app_ddl_list(gui->app, game->id);
}
