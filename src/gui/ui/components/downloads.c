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

#define GUI_RPDL_SEARCH_ID  "rpdl_search"
#define GUI_RPDL_ACCOUNT_ID "rpdl_account"

typedef struct {
    game_id_t id;
    m_string_t query;
    // Of the last search
    m_string_t ran_query;
} gui_rpdl_search_t;

static void gui_ui_rpdl_search_free(void* ctx) {
    gui_rpdl_search_t* search = ctx;
    m_string_clear(search->query);
    m_string_clear(search->ran_query);
    free(search);
}

static void gui_ui_rpdl_search_run(gui_t* gui, gui_rpdl_search_t* search) {
    m_string_set(search->ran_query, search->query);
    app_rpdl_search(gui->app, m_string_get_cstr(search->ran_query));
}

static void gui_ui_rpdl_torrent(gui_t* gui, const rpdl_torrent_t* torrent) {
    app_t* app = gui->app;
    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_Dummy((ImVec2){0.0f, 0.0f});
    ImGui_SameLineEx(0.0f, gui->style->ItemSpacing.x / 2.0f);
    if(ImGui_Button(mdi_open_in_new)) {
        m_string_t url;
        m_string_init(url);
        app_rpdl_torrent_page(app, (*torrent)->id, url);
        app_open_webpage(app, m_string_get_cstr(url));
        m_string_clear(url);
    }
    gui_ui_hover_text(gui, "Open the webpage in browser", NULL, false);
    ImGui_SameLine();
    if(ImGui_Button(mdi_floppy)) {
        app_rpdl_torrent(app, (*torrent)->id, true);
    }
    gui_ui_hover_text(
        gui,
        "Save torrent file to downloads and open with torrent client",
        NULL,
        false);
    ImGui_SameLine();
    if(ImGui_Button(mdi_download_multiple)) {
        app_rpdl_torrent(app, (*torrent)->id, false);
    }
    gui_ui_hover_text(gui, "Open temporary torrent file with torrent client", NULL, false);
    ImGui_TableNextColumn();
    ImGui_TextUnformatted(m_string_get_cstr((*torrent)->title));
    ImGui_TableNextColumn();
    ImGui_TextUnformatted(m_string_get_cstr((*torrent)->seeders));
    ImGui_TableNextColumn();
    ImGui_TextUnformatted(m_string_get_cstr((*torrent)->leechers));
    ImGui_TableNextColumn();
    m_string_t text;
    m_string_init(text);
    downloads_size_format((float64_t)(*torrent)->size, true, text);
    ImGui_TextUnformatted(m_string_get_cstr(text));
    ImGui_TableNextColumn();
    gui_ui_datestamp_format(gui, (*torrent)->date, NULL, text);
    ImGui_PushFont(gui->fonts.mono);
    ImGui_TextUnformatted(m_string_get_cstr(text));
    ImGui_PopFont();
    m_string_clear(text);
    gui_ui_ddl_row_highlight(gui);
}

// Like Python's rpdl.open_search_popup()
static bool gui_ui_rpdl_search_content(gui_t* gui, void* ctx) {
    gui_rpdl_search_t* search = ctx;
    app_t* app = gui->app;
    game_t* const* game = game_ptr_dict_get(app->games, search->id);
    if(game == NULL) return true;
    gui_ui_game_downloads_header(gui, *game);

    const char* button = mdi_magnify " Search";
    ImGui_SetNextItemWidth(
        -(ImGui_CalcTextSize(button).x + 2.0f * gui->style->FramePadding.x) -
        gui->style->ItemSpacing.x);
    const bool entered = gui_ui_input_text(
        gui,
        "###search",
        "Search torrents...",
        search->query,
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui_SameLine();
    if(ImGui_Button(button) || entered) {
        gui_ui_rpdl_search_run(gui, search);
    }

    const app_rpdl_search_state_t state = app_rpdl_search_state(app);
    const rpdl_torrent_array_t* results = app_rpdl_search_results(app);
    if(state != APP_RPDL_SEARCH_DONE || rpdl_torrent_array_empty_p(*results)) {
        ImGui_Text("Running RPDL search for query '%s'...", m_string_get_cstr(search->ran_query));
        ImGui_TextUnformatted("Status:");
        ImGui_SameLine();
        switch(state) {
        case APP_RPDL_SEARCH_NONE:
        case APP_RPDL_SEARCH_RUNNING:
            ImGui_TextUnformatted("Searching...");
            break;
        case APP_RPDL_SEARCH_DONE:
            ImGui_TextUnformatted("No results!");
            break;
        case APP_RPDL_SEARCH_FAILED:
            ImGui_TextUnformatted("Search failed!");
            break;
        }
        return false;
    }

    if(!ImGui_BeginTable("###rpdl_results", 6, ImGuiTableFlags_NoSavedSettings)) return false;
    ImGui_TableSetupScrollFreeze(0, 1);
    ImGui_TableSetupColumnEx("Actions", ImGuiTableColumnFlags_WidthFixed, 0.0f, 0);
    ImGui_TableSetupColumnEx("Title", ImGuiTableColumnFlags_WidthStretch, 0.0f, 0);
    ImGui_TableSetupColumn("Seed", ImGuiTableColumnFlags_None);
    ImGui_TableSetupColumn("Leech", ImGuiTableColumnFlags_None);
    ImGui_TableSetupColumn("Size", ImGuiTableColumnFlags_None);
    ImGui_TableSetupColumn("Date", ImGuiTableColumnFlags_None);
    ImGui_TableHeadersRow();
    int32_t i = 0;
    for each(const rpdl_torrent_t*, torrent, rpdl_torrent_array_t, *results) {
        ImGui_PushIDInt(i++);
        gui_ui_rpdl_torrent(gui, torrent);
        ImGui_PopID();
    }
    ImGui_EndTable();
    return false;
}

void gui_ui_rpdl_search_open(gui_t* gui, game_t* game) {
    static const gui_popup_button_t ok = {.text = mdi_check " Ok"};
    gui_rpdl_search_t* search = malloc(sizeof(gui_rpdl_search_t));
    *search = (gui_rpdl_search_t){.id = game->id};
    m_string_init(search->query);
    m_string_init(search->ran_query);
    rpdl_search_query(m_string_get_cstr(game->name), search->query);
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "RPDL torrent search",
            .id = GUI_RPDL_SEARCH_ID,
            .content = gui_ui_rpdl_search_content,
            .ctx = search,
            .ctx_free = gui_ui_rpdl_search_free,
            .buttons = &ok,
            .buttons_count = 1,
            .footer = "Donate at rpdl.net if you like the torrents!",
            .closable = true,
            .weak = true,
        });
    gui_ui_rpdl_search_run(gui, search);
}

typedef struct {
    m_string_t confirm_password;
} gui_rpdl_account_t;

static void gui_ui_rpdl_account_free(void* ctx) {
    gui_rpdl_account_t* account = ctx;
    m_string_clear(account->confirm_password);
    free(account);
}

static void gui_ui_rpdl_account_closed(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    app_rpdl_login_cancel(gui->app);
}

// Label and input of a row, inputs line up after the longest label
static bool gui_ui_rpdl_account_input(
    gui_t* gui,
    const char* label,
    const char* id,
    m_string_ptr value,
    bool password) {
    const float32_t start = ImGui_GetCursorPosX();
    ImGui_AlignTextToFramePadding();
    ImGui_TextUnformatted(label);
    ImGui_SameLine();
    ImGui_SetCursorPosX(start + ImGui_CalcTextSize("Username:").x + gui->style->ItemSpacing.x);
    ImGui_SetNextItemWidth(gui_ui_size(gui, 320.0f));
    return gui_ui_input_text(
        gui,
        id,
        NULL,
        value,
        password ? ImGuiInputTextFlags_Password : ImGuiInputTextFlags_None);
}

static void gui_ui_rpdl_account_message(const char* message) {
    if(message[0] == '\0') return;
    ImGui_PushTextWrapPos(0.0f);
    ImGui_TextUnformatted(message);
    ImGui_PopTextWrapPos();
}

// Cancel and the action, side by side. Returns true for the action.
static bool gui_ui_rpdl_account_buttons(gui_t* gui, const char* action, bool* cancel) {
    const float32_t width = (ImGui_GetContentRegionAvail().x - gui->style->ItemSpacing.x) / 2.0f;
    if(ImGui_ButtonEx(mdi_cancel " Cancel", (ImVec2){width, 0.0f})) *cancel = true;
    ImGui_SameLine();
    ImGui_BeginDisabled(app_rpdl_login_busy(gui->app));
    const bool clicked = ImGui_ButtonEx(action, (ImVec2){width, 0.0f});
    ImGui_EndDisabled();
    return clicked;
}

// Like the popup of Python's rpdl.login()
static bool gui_ui_rpdl_account_content(gui_t* gui, void* ctx) {
    gui_rpdl_account_t* account = ctx;
    app_t* app = gui->app;
    settings_t* settings = app->settings;
    bool cancel = false;
    const bool registered = app_rpdl_registered(app);
    if(!ImGui_BeginTabBar("RPDL account", ImGuiTabBarFlags_None)) return false;

    if(ImGui_BeginTabItem(
           mdi_login " Login",
           NULL,
           registered ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None)) {
        ImGui_Spacing();
        if(gui_ui_rpdl_account_input(
               gui,
               "Username:",
               "###login_user",
               settings->rpdl_username,
               false)) {
            app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_username);
        }
        if(gui_ui_rpdl_account_input(
               gui,
               "Password:",
               "###login_pass",
               settings->rpdl_password,
               true)) {
            app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_password);
        }
        gui_ui_rpdl_account_message(app_rpdl_login_message(app));
        if(gui_ui_rpdl_account_buttons(gui, mdi_login " Login", &cancel)) {
            app_rpdl_login_submit(app);
        }
        ImGui_EndTabItem();
    }

    if(ImGui_BeginTabItem(mdi_account_plus " Register", NULL, ImGuiTabItemFlags_None)) {
        ImGui_Spacing();
        ImGui_AlignTextToFramePadding();
        ImGui_TextUnformatted("If you have issues registering, try from the");
        ImGui_SameLine();
        if(ImGui_SmallButton("website " mdi_open_in_app)) {
            m_string_t url;
            m_string_init_printf(url, "%s/register", app->rpdl_host);
            app_open_webpage(app, m_string_get_cstr(url));
            m_string_clear(url);
        }
        if(gui_ui_rpdl_account_input(
               gui,
               "Username:",
               "###register_user",
               settings->rpdl_username,
               false)) {
            app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_username);
        }
        if(gui_ui_rpdl_account_input(
               gui,
               "Password:",
               "###register_pass",
               settings->rpdl_password,
               true)) {
            app_setting_changed(app, DB_SETTINGS_COLUMN_rpdl_password);
        }
        gui_ui_rpdl_account_input(
            gui,
            "Confirm:",
            "###confirm_password",
            account->confirm_password,
            true);
        gui_ui_rpdl_account_message(app_rpdl_register_message(app));
        if(gui_ui_rpdl_account_buttons(gui, mdi_account_plus " Register", &cancel)) {
            app_rpdl_register_submit(app, m_string_get_cstr(account->confirm_password));
        }
        ImGui_EndTabItem();
    }
    ImGui_EndTabBar();
    // Closing it gives up on the login
    return cancel;
}

void gui_ui_rpdl(gui_t* gui) {
    const uint32_t prompt = app_rpdl_login_prompt(gui->app);
    if(prompt == gui->ui_state.rpdl_prompt) return;
    gui->ui_state.rpdl_prompt = prompt;
    // Logged in or given up
    gui_ui_popup_close(gui, GUI_RPDL_ACCOUNT_ID);
    if(prompt == 0) return;
    gui_rpdl_account_t* account = malloc(sizeof(gui_rpdl_account_t));
    m_string_init(account->confirm_password);
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "RPDL account",
            .id = GUI_RPDL_ACCOUNT_ID,
            .content = gui_ui_rpdl_account_content,
            .ctx = account,
            .ctx_free = gui_ui_rpdl_account_free,
            .on_close = gui_ui_rpdl_account_closed,
            .closable = true,
            .weak = true,
        });
}
