#include "_side_bar.h"

static void gui_ui_side_bar_extension_buttons(gui_t* gui) {
    const settings_t* settings = gui->app->settings;
    const bool integrated = settings->browser != NULL &&
                            settings->browser->hash == BROWSER_HASH_INTEGRATED;
    const char* cant_install = integrated ?
                                   "You have selected the Integrated browser, this "
                                   "already includes the extension!" :
                               !settings->rpc_enabled ?
                                   "RPC must be enabled for the browser extension to work!" :
                                   NULL;
    const float32_t width = (gui_ui_side_bar_right_width(gui) - gui->style->ItemSpacing.x) / 2.0f;

    ImGui_BeginDisabled(cant_install != NULL);
    if(ImGui_ButtonEx(mdi_google_chrome, (ImVec2){width, 0.0f})) {
        // TODO: Ok opens the browser extensions folder
        static const gui_popup_button_t buttons[] = {
            {.text = mdi_check " Ok"},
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
        // TODO: open the addon page, the beta one in beta builds:
        // https://addons.mozilla.org/firefox/addon/f95checker-browser-addon/
        // https://addons.mozilla.org/firefox/addon/f95checker-beta-browser-addon/
    }
    ImGui_EndDisabled();
    if(cant_install != NULL) {
        gui_ui_hover_text(gui, cant_install, NULL, false);
    }
}

void gui_ui_side_bar_extension(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Extension", true)) return;

    gui_ui_side_bar_label(
        gui,
        "RPC enabled:",
        "The RPC allows other programs on your pc to interact with F95Checker via the API on "
        "http://127.0.0.1:57095. Essentially this is what makes the web browser extension work. "
        "Disable this if you are having issues with the RPC, but do note that doing so will "
        "prevent the extension from working at all.");
    if(SIDE_BAR_CHECKBOX(gui, rpc_enabled)) {
        // TODO: start or stop the RPC server
    }

    gui_ui_side_bar_label(gui, "Install extension:", NULL);
    gui_ui_side_bar_extension_buttons(gui);

    gui_ui_side_bar_label(
        gui,
        "Icon glow:",
        "Icons in some locations will cast colored shadow to improve visibility.");
    SIDE_BAR_CHECKBOX(gui, ext_icon_glow);

    gui_ui_side_bar_label(
        gui,
        "Highlight tags:",
        "To change tag preferences go to 'Interface' > 'Tags to highlight'.");
    SIDE_BAR_CHECKBOX(gui, ext_highlight_tags);

    gui_ui_side_bar_label(
        gui,
        "Add in background:",
        "Don't open F95Checker window after adding a game.");
    SIDE_BAR_CHECKBOX(gui, ext_background_add);

    gui_ui_side_bar_section_end(gui);
}
