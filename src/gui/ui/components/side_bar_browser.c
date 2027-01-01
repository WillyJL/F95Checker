#include "_side_bar.h"

static void gui_ui_side_bar_custom_browser_picked(
    gui_t* gui,
    const char* path,
    int32_t button,
    void* ctx) {
    UNUSED(button);
    UNUSED(ctx);
    if(path == NULL) return;
    m_string_set_cstr(gui->app->settings->browser_custom_executable, path);
    app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser_custom_executable);
}

static bool gui_ui_side_bar_custom_browser(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    settings_t* settings = gui->app->settings;

    ImGui_TextUnformatted("Executable: ");
    ImGui_SameLine();
    const float32_t pos = ImGui_GetCursorPosX();
    if(gui_ui_input_text(
           gui,
           "###browser_custom_executable",
           NULL,
           settings->browser_custom_executable,
           ImGuiInputTextFlags_None)) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser_custom_executable);
    }
    if(ImGui_BeginPopupContextItemEx(
           "###browser_custom_executable_context",
           ImGuiPopupFlags_MouseButtonRight)) {
        if(gui_ui_text_context_ex(gui, settings->browser_custom_executable, true, false)) {
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser_custom_executable);
        }
        ImGui_EndPopup();
    }
    ImGui_SameLine();
    if(ImGui_Button(mdi_folder_open_outline)) {
        gui_ui_file_picker_open(
            gui,
            &(gui_file_picker_params_t){
                .title = "Select or drop browser executable",
                .start_dir = m_string_get_cstr(settings->browser_custom_executable),
                .callback = gui_ui_side_bar_custom_browser_picked,
            });
    }
    ImGui_SameLineEx(0.0f, 0.0f);
    const float32_t args_width = ImGui_GetCursorPosX() - pos;
    ImGui_Dummy((ImVec2){0.0f, 0.0f});

    ImGui_TextUnformatted("Arguments: ");
    ImGui_SameLine();
    ImGui_SetCursorPosX(pos);
    ImGui_SetNextItemWidth(args_width);
    if(gui_ui_input_text(
           gui,
           "###browser_custom_arguments",
           NULL,
           settings->browser_custom_arguments,
           ImGuiInputTextFlags_None)) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser_custom_arguments);
    }
    if(ImGui_BeginPopupContextItemEx(
           "###browser_custom_arguments_context",
           ImGuiPopupFlags_MouseButtonRight)) {
        if(gui_ui_text_context_ex(gui, settings->browser_custom_arguments, true, false)) {
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser_custom_arguments);
        }
        ImGui_EndPopup();
    }
    return false;
}

static void gui_ui_side_bar_browser_combo(gui_t* gui) {
    settings_t* settings = gui->app->settings;
    const char* preview = settings->browser != NULL ? m_string_get_cstr(settings->browser->name) :
                                                      "";
    if(!ImGui_BeginCombo("###browser", preview, ImGuiComboFlags_None)) return;
    int32_t i = 0;
    for each(browser_t*, browser, browser_list_t, gui->app->browsers) {
        const bool selected = *browser == settings->browser;
        ImGui_PushIDInt(i++);
        if(ImGui_SelectableEx(
               m_string_get_cstr((*browser)->name),
               selected,
               ImGuiSelectableFlags_None,
               (ImVec2){0.0f, 0.0f}) &&
           !selected) {
            settings->browser = *browser;
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser);
        }
        if(selected) {
            ImGui_SetItemDefaultFocus();
        }
        ImGui_PopID();
    }
    ImGui_EndCombo();
}

static bool gui_ui_side_bar_browser_is(gui_t* gui, browser_hash_t hash) {
    return gui->app->settings->browser != NULL && gui->app->settings->browser->hash == hash;
}

static bool gui_ui_side_bar_not_custom_browser(gui_t* gui) {
    return !gui_ui_side_bar_browser_is(gui, BROWSER_HASH_CUSTOM);
}

static bool gui_ui_side_bar_custom_browser_selected(gui_t* gui) {
    return gui_ui_side_bar_browser_is(gui, BROWSER_HASH_CUSTOM);
}

static void gui_ui_side_bar_custom_browser_open(gui_t* gui) {
    static const gui_popup_button_t ok = {.text = mdi_check " Ok"};
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "Configure custom browser",
            .content = gui_ui_side_bar_custom_browser,
            .buttons = &ok,
            .buttons_count = 1,
            .closable = true,
            .weak = true,
        });
}

static void gui_ui_side_bar_extension_folder_open(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    app_browser_extensions_open(gui->app);
}

static void gui_ui_side_bar_extension_install(gui_t* gui) {
    const char* cant_install =
        gui_ui_side_bar_browser_is(gui, BROWSER_HASH_INTEGRATED) ?
            "You have selected the Integrated browser, this already includes the extension!" :
        !gui->app->settings->rpc_enabled ?
            "RPC must be enabled for the browser extension to work!" :
            NULL;
    const float32_t width = (gui_ui_side_bar_right_width(gui) - gui->style->ItemSpacing.x) / 2.0f;

    ImGui_BeginDisabled(cant_install != NULL);
    if(ImGui_ButtonEx(mdi_google_chrome, (ImVec2){width, 0.0f})) {
        static const gui_popup_button_t buttons[] = {
            {.text = mdi_check " Ok", .func = gui_ui_side_bar_extension_folder_open},
            {.text = mdi_cancel " Cancel"},
        };
        gui_ui_msgbox_push(
            gui,
            msgbox_init(
                MSGBOX_LEVEL_INFO,
                "Chrome extension",
                "Unfortunately, the F95Checker extension is banned from the Chrome Webstore.\n"
                "Therefore, you must install it manually via developer mode:\n"
                " - Open your Chromium-based browser\n"
                " - Navigate to 'chrome://extensions/'\n"
                " - Enable the 'Developer mode' toggle\n"
                " - Refresh the page\n"
                " - Click Ok below and drag 'chrome.zip' into your browser window\n"),
            buttons,
            ARRAY_LEN(buttons),
            NULL,
            NULL);
    }
    ImGui_EndDisabled();
    if(cant_install != NULL) {
        gui_ui_hover_text(gui, cant_install, NULL, false);
    }
    ImGui_SameLine();
    ImGui_BeginDisabled(cant_install != NULL);
    if(ImGui_ButtonEx(mdi_firefox, (ImVec2){width, 0.0f})) {
        // TODO: the release one in release builds, there are only beta builds so far:
        // https://addons.mozilla.org/firefox/addon/f95checker-browser-addon/
        app_open_webpage(
            gui->app,
            "https://addons.mozilla.org/firefox/addon/f95checker-beta-browser-addon/");
    }
    ImGui_EndDisabled();
    if(cant_install != NULL) {
        gui_ui_hover_text(gui, cant_install, NULL, false);
    }
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Opening links"),
    {
        .type = SIDE_BAR_ROW_CUSTOM,
        .label = "Browser:",
        .tooltip = "All the options you select here ONLY affect how F95Checker opens links for "
                   "you, it DOES NOT affect how this tool operates internally. F95Checker DOES NOT "
                   "interact with your browsers in any meaningful way, it uses a separate session "
                   "just for itself.",
        .draw = gui_ui_side_bar_browser_combo,
    },
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Custom browser:",
        .button = "Configure",
        .action = gui_ui_side_bar_custom_browser_open,
        .hidden = gui_ui_side_bar_not_custom_browser,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, browser_private),
        .label = "Private mode:",
        .hidden = gui_ui_side_bar_custom_browser_selected,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, browser_html),
        .label = "Download pages:",
        .tooltip = "With this enabled links will first be downloaded by F95Checker and then opened "
                   "as simple HTML files in your browser. This might be useful if you use private "
                   "mode because the page will load as if you were logged in, allowing you to see "
                   "links and spoiler content without actually logging in.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, copy_urls_as_bbcode),
        .label = "Copy links as BBCode:",
    },

    SIDE_BAR_GROUP("Integrated browser"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, software_webview),
        .label = "Software webview:",
        .tooltip = "Forces software mode for integrated browser webview, disables GPU "
                   "acceleration. Enable if you have issues with the integrated browser not "
                   "rendering correctly.",
    },

    SIDE_BAR_GROUP("Extension"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, rpc_enabled),
        .label = "RPC enabled:",
        .tooltip = "The RPC allows other programs on your pc to interact with F95Checker via the "
                   "API on http://127.0.0.1:57095. Essentially this is what makes the web browser "
                   "extension work. Disable this if you are having issues with the RPC, but do "
                   "note that doing so will prevent the extension from working at all.",
    },
    {
        .type = SIDE_BAR_ROW_CUSTOM,
        .label = "Install extension:",
        .draw = gui_ui_side_bar_extension_install,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, ext_icon_glow),
        .label = "Icon glow:",
        .tooltip = "Icons in some locations will cast colored shadow to improve visibility.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, ext_highlight_tags),
        .label = "Highlight tags:",
        .tooltip = "To change tag preferences go to 'Interface' > 'Tags to highlight'.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, ext_background_add),
        .label = "Add in background:",
        .tooltip = "Don't open F95Checker window after adding a game.",
    },
};
SIDE_BAR_SECTION(side_bar_browser, "Browser", rows);
