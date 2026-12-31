#include "_side_bar.h"

#include "gui/background.h"

static ImVec2 gui_ui_side_bar_text_box_size(gui_t* gui) {
    return (ImVec2){
        MIN(gui_ui_size(gui, 600.0f), gui->io->DisplaySize.x * 0.6f),
        gui->io->DisplaySize.y * 0.6f,
    };
}

static void gui_ui_side_bar_text_free(void* ctx) {
    m_string_clear(ctx);
    free(ctx);
}

static bool gui_ui_side_bar_import_links(gui_t* gui, void* ctx) {
    m_string_ptr links = ctx;
    ImGui_TextUnformatted(
        "Any kind of F95zone thread link, preferably 1 per line. Will be parsed and cleaned,\n"
        "so don't worry about tidiness and paste like it's anarchy!");
    gui_ui_input_text_multiline(
        gui,
        "###import_links",
        links,
        gui_ui_side_bar_text_box_size(gui),
        ImGuiInputTextFlags_None);
    if(ImGui_BeginPopupContextItemEx("###import_links_context", ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_text_context_ex(gui, links, true, false);
        ImGui_EndPopup();
    }
    return false;
}

static void gui_ui_side_bar_import_links_add(gui_t* gui, void* ctx) {
    f95zone_thread_match_array_t matches;
    f95zone_thread_match_array_init(matches);
    f95zone_extract_thread_matches(m_string_get_cstr(ctx), matches);
    gui_ui_games_add(gui, matches, true, false);
    f95zone_thread_match_array_clear(matches);
}

// Read only text with a copy context menu, ctx is the text
static bool gui_ui_side_bar_export_text(gui_t* gui, void* ctx) {
    gui_ui_input_text_multiline(
        gui,
        "###export_text",
        ctx,
        gui_ui_side_bar_text_box_size(gui),
        ImGuiInputTextFlags_ReadOnly);
    if(ImGui_BeginPopupContextItemEx("###export_text_context", ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_text_context(gui, ctx, false);
        ImGui_EndPopup();
    }
    return false;
}

static void gui_ui_side_bar_export_push(gui_t* gui, const char* title, m_string_ptr text) {
    static const gui_popup_button_t ok = {.text = mdi_check " Ok"};
    m_string_ptr ctx = malloc(sizeof(m_string_t));
    m_string_init_move(ctx, text);
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = title,
            .content = gui_ui_side_bar_export_text,
            .ctx = ctx,
            .ctx_free = gui_ui_side_bar_text_free,
            .buttons = &ok,
            .buttons_count = 1,
            .closable = true,
            .weak = true,
        });
}

static void gui_ui_side_bar_import_links_open(gui_t* gui) {
    m_string_ptr links = malloc(sizeof(m_string_t));
    m_string_init(links);
    const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Import", .func = gui_ui_side_bar_import_links_add, .ctx = links},
        {.text = mdi_cancel " Cancel"},
    };
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "Import thread links",
            .content = gui_ui_side_bar_import_links,
            .ctx = links,
            .ctx_free = gui_ui_side_bar_text_free,
            .buttons = buttons,
            .buttons_count = ARRAY_LEN(buttons),
            .closable = true,
            .weak = false,
        });
}

static void gui_ui_side_bar_export_links(gui_t* gui) {
    m_string_t links;
    m_string_init(links);
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, gui->app->games) {
        if(!m_string_empty_p(links)) {
            m_string_push_back(links, '\n');
        }
        m_string_cat(links, pair->value->url);
    }
    gui_ui_side_bar_export_push(gui, "Export thread links", links);
}

static void gui_ui_side_bar_export_unknown_tags(gui_t* gui) {
    m_string_t tags;
    m_string_init(tags);
    game_unknown_tags_join(gui->app->games, tags);
    gui_ui_side_bar_export_push(gui, "Export unknown tags", tags);
}

static void gui_ui_side_bar_clear_cookies(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    app_cookies_clear(gui->app);
}

static void gui_ui_side_bar_clear_rpdl(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    settings_t* settings = gui->app->settings;
    m_string_reset(settings->rpdl_username);
    m_string_reset(settings->rpdl_password);
    m_string_reset(settings->rpdl_token);
    app_setting_changed(gui->app, DB_SETTINGS_COLUMN_rpdl_username);
    app_setting_changed(gui->app, DB_SETTINGS_COLUMN_rpdl_password);
    app_setting_changed(gui->app, DB_SETTINGS_COLUMN_rpdl_token);
}

static void gui_ui_side_bar_clear_github(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    m_string_reset(gui->app->settings->github_token);
    app_setting_changed(gui->app, DB_SETTINGS_COLUMN_github_token);
}

static void gui_ui_side_bar_clear_confirm(
    gui_t* gui,
    const char* title,
    const char* message,
    void (*clear)(gui_t* gui, void* ctx)) {
    const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Yes", .func = clear},
        {.text = mdi_cancel " No"},
    };
    gui_ui_msgbox_push(
        gui,
        msgbox_init(MSGBOX_LEVEL_WARN, title, message),
        buttons,
        ARRAY_LEN(buttons),
        NULL,
        NULL);
}

static void gui_ui_side_bar_clear_cookies_confirm(gui_t* gui) {
    gui_ui_side_bar_clear_confirm(
        gui,
        "Clear cookies",
        "Are you sure you want to clear your session cookies?\n"
        "This will invalidate your login session, but might help\n"
        "if you are having issues.",
        gui_ui_side_bar_clear_cookies);
}

static void gui_ui_side_bar_clear_rpdl_confirm(gui_t* gui) {
    gui_ui_side_bar_clear_confirm(
        gui,
        "Clear RPDL session",
        "Are you sure you want to clear your RPDL session?\n"
        "You will need to sign in to RPDL again to use torrents.",
        gui_ui_side_bar_clear_rpdl);
}

static void gui_ui_side_bar_clear_github_confirm(gui_t* gui) {
    gui_ui_side_bar_clear_confirm(
        gui,
        "Clear GitHub session",
        "Are you sure you want to clear your GitHub session?\n"
        "You will need to sign in to GitHub again to download new beta versions.",
        gui_ui_side_bar_clear_github);
}

static void gui_ui_side_bar_import_picked(gui_t* gui, const char* path, int32_t button, void* ctx) {
    UNUSED(button);
    if(path == NULL) return;
    if(ctx != NULL) {
        app_import_bookmarks(gui->app, path);
    } else {
        app_import_url_shortcut(gui->app, path);
    }
}

static void gui_ui_side_bar_import_bookmarks_pick(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    gui_ui_file_picker_open(
        gui,
        &(gui_file_picker_params_t){
            .title = "Select or drop bookmark file",
            .callback = gui_ui_side_bar_import_picked,
            .ctx = (void*)true,
        });
}

static void gui_ui_side_bar_import_bookmarks(gui_t* gui) {
    static const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Ok", .func = gui_ui_side_bar_import_bookmarks_pick},
        {.text = mdi_cancel " Cancel"},
    };
    gui_ui_msgbox_push(
        gui,
        msgbox_init(
            MSGBOX_LEVEL_INFO,
            "Bookmark file",
            "F95Checker can import your browser bookmarks using an exported bookmark HTML.\n"
            "Exporting such a file may vary between browsers, but generally speaking you need to:\n"
            " - Open your browser's bookmark manager\n"
            " - Find an import / export section, menu or dropdown\n"
            " - Click export as HTML\n"
            " - Save the file in some place you can find easily\n"
            "\n"
            "Once you have done this click Ok and select this file."),
        buttons,
        ARRAY_LEN(buttons),
        NULL,
        NULL);
}

static void gui_ui_side_bar_import_f95zone_watched(gui_t* gui) {
    gui_import_f95zone(gui, false);
}

static void gui_ui_side_bar_import_f95zone_bookmarks(gui_t* gui) {
    gui_import_f95zone(gui, true);
}

static void gui_ui_side_bar_import_url_shortcut(gui_t* gui) {
    gui_ui_file_picker_open(
        gui,
        &(gui_file_picker_params_t){
            .title = "Select or drop shortcut file",
            .callback = gui_ui_side_bar_import_picked,
            .ctx = NULL,
        });
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Import"),
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Thread links:",
        .tooltip = "Paste any kind of F95zone thread links to add them all at once.",
        .button = "Paste",
        .action = gui_ui_side_bar_import_links_open,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "F95zone watched:",
        .button = "Import",
        .action = gui_ui_side_bar_import_f95zone_watched,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "F95zone bookmarks:",
        .button = "Import",
        .action = gui_ui_side_bar_import_f95zone_bookmarks,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Browser bookmarks:",
        .tooltip = "You can also drag and drop .html and .url files into the window for this!",
        .button = "Import",
        .action = gui_ui_side_bar_import_bookmarks,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "URL shortcut file:",
        .tooltip = "You can also drag and drop .html and .url files into the window for this!",
        .button = "Import",
        .action = gui_ui_side_bar_import_url_shortcut,
    },

    SIDE_BAR_GROUP("Export"),
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Thread links:",
        .button = "Export",
        .action = gui_ui_side_bar_export_links,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Unknown tags:",
        .button = "Export",
        .action = gui_ui_side_bar_export_unknown_tags,
    },

    SIDE_BAR_GROUP("Clear"),
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Cookies:",
        .tooltip = "Logs out of F95zone.",
        .button = "Clear",
        .action = gui_ui_side_bar_clear_cookies_confirm,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "RPDL session:",
        .button = "Clear",
        .action = gui_ui_side_bar_clear_rpdl_confirm,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "GitHub session:",
        .button = "Clear",
        .action = gui_ui_side_bar_clear_github_confirm,
    },
};
SIDE_BAR_SECTION(side_bar_data, "Data", rows);
