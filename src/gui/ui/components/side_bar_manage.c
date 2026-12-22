#include "_side_bar.h"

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
        gui_ui_text_context(gui, links, true);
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

static void gui_ui_side_bar_import(gui_t* gui, float32_t offset) {
    const ImVec2 size = {-offset, 0.0f};
    if(ImGui_ButtonEx("Thread links", size)) {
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
    // TODO: F95zone watched and bookmarks, browser bookmarks and url shortcut files, and the hint
    // about dropping files on the window for the last two
    ImGui_BeginDisabled(true);
    ImGui_ButtonEx("F95zone watched", size);
    ImGui_ButtonEx("F95zone bookmarks", size);
    ImGui_ButtonEx("Browser bookmarks", size);
    ImGui_ButtonEx("URL Shortcut file", size);
    ImGui_EndDisabled();
}

static void gui_ui_side_bar_export(gui_t* gui, float32_t offset) {
    const ImVec2 size = {-offset, 0.0f};
    if(ImGui_ButtonEx("Thread links", size)) {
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
    if(ImGui_ButtonEx("Unknown tags", size)) {
        m_string_t tags;
        m_string_init(tags);
        game_unknown_tags_join(gui->app->games, tags);
        gui_ui_side_bar_export_push(gui, "Export unknown tags", tags);
    }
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

static void gui_ui_side_bar_clear(gui_t* gui, float32_t offset) {
    const ImVec2 size = {-offset, 0.0f};
    if(ImGui_ButtonEx("All cookies", size)) {
        gui_ui_side_bar_clear_confirm(
            gui,
            "Clear cookies",
            "Are you sure you want to clear your session cookies?\n"
            "This will invalidate your login session, but might help\n"
            "if you are having issues.",
            gui_ui_side_bar_clear_cookies);
    }
    if(ImGui_ButtonEx("RPDL session", size)) {
        gui_ui_side_bar_clear_confirm(
            gui,
            "Clear RPDL session",
            "Are you sure you want to clear your RPDL session?\n"
            "You will need to sign in to RPDL again to use torrents.",
            gui_ui_side_bar_clear_rpdl);
    }
    if(ImGui_ButtonEx("GitHub session", size)) {
        gui_ui_side_bar_clear_confirm(
            gui,
            "Clear GitHub session",
            "Are you sure you want to clear your GitHub session?\n"
            "You will need to sign in to GitHub again to download new beta versions.",
            gui_ui_side_bar_clear_github);
    }
}

// Import, export and clear trees, spanning both columns
static void gui_ui_side_bar_manage_trees(gui_t* gui) {
    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    const ImVec2 pos = ImGui_GetCursorPos();
    ImGui_TableNextColumn();
    ImGui_SetCursorPos(pos);
    ImGui_BeginGroup();
    if(ImGui_TreeNodeEx("Import", ImGuiTreeNodeFlags_SpanAvailWidth)) {
        gui_ui_side_bar_import(gui, ImGui_GetCursorPosX() - pos.x);
        ImGui_TreePop();
    }
    if(ImGui_TreeNodeEx("Export", ImGuiTreeNodeFlags_SpanAvailWidth)) {
        gui_ui_side_bar_export(gui, ImGui_GetCursorPosX() - pos.x);
        ImGui_TreePop();
    }
    if(ImGui_TreeNodeEx("Clear", ImGuiTreeNodeFlags_SpanAvailWidth)) {
        gui_ui_side_bar_clear(gui, ImGui_GetCursorPosX() - pos.x);
        ImGui_TreePop();
    }
    ImGui_EndGroup();
    ImGui_Spacing();
}

// Path for this os, or the fallback if unset
static const char* gui_ui_side_bar_os_path(plat_path_t* const* paths, const char* fallback) {
    plat_path_t* path = paths[PLAT_OS];
    if(path == NULL || plat_path_cstr(path)[0] == '\0') return fallback;
    return plat_path_cstr(path);
}

void gui_ui_side_bar_manage(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Manage", true)) return;
    settings_t* settings = gui->app->settings;
    const ImVec2 right_size = {gui_ui_side_bar_right_width(gui), 0.0f};
    char tooltip[1024];

    gui_ui_side_bar_manage_trees(gui);

    gui_ui_side_bar_label(
        gui,
        "F95Checker Beta:",
        "Whether F95Checker will update to beta versions instead of stable ones.");
    if(SIDE_BAR_CHECKBOX(gui, app_beta_updates)) {
        // TODO: check for updates again
    }

    gui_ui_side_bar_label(
        gui,
        "Ask exe on add:",
        "When this is enabled you will be asked to select a game executable right after adding the "
        "game to F95Checker.");
    SIDE_BAR_CHECKBOX(gui, select_executable_after_add);

    gui_ui_side_bar_label(
        gui,
        "Installed on add:",
        "When this is enabled games will be marked as installed by default when first added to "
        "F95Checker.");
    SIDE_BAR_CHECKBOX(gui, mark_installed_after_add);

    snprintf(
        tooltip,
        sizeof(tooltip),
        "This setting indicates what folder you keep all your games in (if you're organized). "
        "Executables inside this folder are remembered relatively, this means you can select the "
        "executables with this setting on, then move your entire folder, update this setting, and "
        "all the executables are still valid.\n"
        "This setting is OS dependent, it has different values for different operating systems "
        "you use F95Checker on.\n\n"
        "Current value: %s",
        gui_ui_side_bar_os_path(settings->default_exe_dir, "Unset"));
    gui_ui_side_bar_label(gui, "Set exe dir:", tooltip);
    // TODO: pick with the dir picker, then validate executables
    ImGui_BeginDisabled(true);
    ImGui_ButtonEx("Choose###default_exe_dir", right_size);
    ImGui_EndDisabled();

    gui_ui_side_bar_label(
        gui,
        "Exe Wrappers:",
        "Customize how executables are launched by default for each game engine / media type.\n"
        "Useful for specifying custom ways to open them, like Wine/Proton for Windows games on "
        "Linux/macOS or a media player for animation/comic collections.\n"
        "Can also be used to specify custom arguments, to the exe or to a wrapper.");
    // TODO: exe wrappers popup, with wine runners
    ImGui_BeginDisabled(true);
    ImGui_ButtonEx("Configure", right_size);
    ImGui_EndDisabled();

    char downloads[512];
    snprintf(downloads, sizeof(downloads), "%s/Downloads", getenv("HOME") ?: "~");
    snprintf(
        tooltip,
        sizeof(tooltip),
        "Where downloads will be saved to. Currently, only F95zone Donor DDL downloads are "
        "supported in F95Checker, but this setting is also used for saving RPDL torrent files.\n"
        "This setting is OS dependent, it has different values for different operating systems "
        "you use F95Checker on.\n\n"
        "Current value: %s\n\n"
        "For other download types, you may want to consider a download manager like JDownloader2, "
        "and configure it to monitor the clipboard: then you will be able to copy links and have "
        "them automatically download in your external download manager.",
        gui_ui_side_bar_os_path(settings->downloads_dir, downloads));
    gui_ui_side_bar_label(gui, "Downloads dir:", tooltip);
    // TODO: pick with the dir picker
    ImGui_BeginDisabled(true);
    ImGui_ButtonEx("Choose###downloads_dir", right_size);
    ImGui_EndDisabled();

    gui_ui_side_bar_label(
        gui,
        "Extract downloads:",
        "Whether to extract downloads, if they are archives. Currently, only F95zone Donor DDL "
        "downloads are supported in F95Checker.");
    SIDE_BAR_CHECKBOX(gui, downloads_extract);

    gui_ui_side_bar_label(gui, "Show remove button:", NULL);
    SIDE_BAR_CHECKBOX(gui, show_remove_btn);

    gui_ui_side_bar_label(gui, "Confirm when removing:", NULL);
    SIDE_BAR_CHECKBOX(gui, confirm_on_remove);

    gui_ui_side_bar_label(
        gui,
        "Weighted score:",
        "Use weighted rating algorithm when sorting table by forum score.\n"
        "You can see the final value used by hovering over the score number.");
    if(SIDE_BAR_CHECKBOX(gui, weighted_score)) {
        gui->ui_state.need_game_index_rebuild = true;
    }

    gui_ui_side_bar_label(
        gui,
        "Custom game:",
        "Add a custom game that is untied from F95zone. Useful for games removed for breaking "
        "forum rules, or for adding games from other platforms. Custom games are not checked for "
        "updates and you have to add the core details (name, url, version...) yourself. You can "
        "later convert a custom game to an F95zone game from the info popup.");
    // TODO: create a custom game and open its info popup
    ImGui_BeginDisabled(true);
    ImGui_ButtonEx("Add", right_size);
    ImGui_EndDisabled();

    gui_ui_side_bar_section_end(gui);
}
