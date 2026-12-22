#include "_side_bar.h"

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
        if(gui_ui_text_context(gui, settings->browser_custom_executable, true)) {
            app_setting_changed(gui->app, DB_SETTINGS_COLUMN_browser_custom_executable);
        }
        ImGui_EndPopup();
    }
    ImGui_SameLine();
    // TODO: pick the executable with the file picker
    ImGui_BeginDisabled(true);
    ImGui_Button(mdi_folder_open_outline);
    ImGui_EndDisabled();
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
        if(gui_ui_text_context(gui, settings->browser_custom_arguments, true)) {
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

void gui_ui_side_bar_browser(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Browser", true)) return;
    settings_t* settings = gui->app->settings;

    gui_ui_side_bar_label(
        gui,
        "Browser:",
        "All the options you select here ONLY affect how F95Checker opens links for you, it DOES "
        "NOT affect how this tool operates internally. F95Checker DOES NOT interact with your "
        "browsers in any meaningful way, it uses a separate session just for itself.");
    gui_ui_side_bar_browser_combo(gui);

    if(settings->browser != NULL && settings->browser->hash == BROWSER_HASH_CUSTOM) {
        gui_ui_side_bar_label(gui, "Custom browser:", NULL);
        if(ImGui_ButtonEx("Configure", (ImVec2){gui_ui_side_bar_right_width(gui), 0.0f})) {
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
    } else {
        gui_ui_side_bar_label(gui, "Use private mode:", NULL);
        SIDE_BAR_CHECKBOX(gui, browser_private);
    }

    gui_ui_side_bar_label(
        gui,
        "Download pages:",
        "With this enabled links will first be downloaded by F95Checker and then opened as simple "
        "HTML files in your browser. This might be useful if you use private mode because the page "
        "will load as if you were logged in, allowing you to see links and spoiler content without "
        "actually logging in.");
    SIDE_BAR_CHECKBOX(gui, browser_html);

    gui_ui_side_bar_label(
        gui,
        "Software Webview:",
        "Forces software mode for integrated browser webview, disables GPU acceleration. Enable if "
        "you have issues with the integrated browser not rendering correctly.");
    SIDE_BAR_CHECKBOX(gui, software_webview);

    gui_ui_side_bar_label(gui, "Copy game links as BBcode:", NULL);
    SIDE_BAR_CHECKBOX(gui, copy_urls_as_bbcode);

    gui_ui_side_bar_section_end(gui);
}
