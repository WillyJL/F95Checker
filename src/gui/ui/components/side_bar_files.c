#include "_side_bar.h"

// Path for this os, or the fallback if unset
static void gui_ui_side_bar_os_path(
    plat_path_t* const* paths,
    const char* fallback,
    m_string_ptr out) {
    plat_path_t* path = paths[PLAT_OS];
    const bool unset = path == NULL || plat_path_cstr(path)[0] == '\0';
    m_string_set(out, unset ? fallback : plat_path_cstr(path));
}

static void gui_ui_side_bar_exe_dir(gui_t* gui, m_string_ptr out) {
    gui_ui_side_bar_os_path(gui->app->settings->default_exe_dir, "Unset", out);
}

static void gui_ui_side_bar_downloads_dir(gui_t* gui, m_string_ptr out) {
    plat_path_t* fallback = app_default_downloads_dir();
    gui_ui_side_bar_os_path(gui->app->settings->downloads_dir, plat_path_cstr(fallback), out);
    plat_path_free(fallback);
}

// Cancelling unsets it, like Python, there is no other way to
static void gui_ui_side_bar_dir_picked(gui_t* gui, const char* path, int32_t button, void* ctx) {
    UNUSED(button);
    const db_settings_column_t column = (db_settings_column_t)(uintptr_t)ctx;
    settings_t* settings = gui->app->settings;
    plat_path_t* const* paths = column == DB_SETTINGS_COLUMN_default_exe_dir ?
                                    settings->default_exe_dir :
                                    settings->downloads_dir;
    plat_path_set(paths[PLAT_OS], path != NULL ? path : "");
    app_setting_changed(gui->app, column);
    // TODO: validate executables after changing the games folder, like Python
}

static void gui_ui_side_bar_exe_dir_choose(gui_t* gui) {
    gui_ui_file_picker_open(
        gui,
        &(gui_file_picker_params_t){
            .title = "Select or drop default exe dir",
            .dir = true,
            .start_dir = plat_path_cstr(gui->app->settings->default_exe_dir[PLAT_OS]),
            .callback = gui_ui_side_bar_dir_picked,
            .ctx = (void*)(uintptr_t)DB_SETTINGS_COLUMN_default_exe_dir,
        });
}

static void gui_ui_side_bar_downloads_dir_choose(gui_t* gui) {
    gui_ui_file_picker_open(
        gui,
        &(gui_file_picker_params_t){
            .title = "Select or drop downloads dir",
            .dir = true,
            .start_dir = plat_path_cstr(gui->app->settings->downloads_dir[PLAT_OS]),
            .callback = gui_ui_side_bar_dir_picked,
            .ctx = (void*)(uintptr_t)DB_SETTINGS_COLUMN_downloads_dir,
        });
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Executables"),
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Games folder:",
        .tooltip = "This setting indicates what folder you keep all your games in (if you're "
                   "organized). Executables inside this folder are remembered relatively, this "
                   "means you can select the executables with this setting on, then move your "
                   "entire folder, update this setting, and all the executables are still valid.\n"
                   "This setting is OS dependent, it has different values for different operating "
                   "systems you use F95Checker on.",
        .button = "Choose",
        .action = gui_ui_side_bar_exe_dir_choose,
    },
    {
        .type = SIDE_BAR_ROW_INFO,
        .label = mdi_folder_outline,
        .info = gui_ui_side_bar_exe_dir,
    },
    // TODO: exe wrappers popup, with wine runners
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Exe wrappers:",
        .tooltip = "Customize how executables are launched by default for each game engine / media "
                   "type.\n"
                   "Useful for specifying custom ways to open them, like Wine/Proton for Windows "
                   "games on Linux/macOS or a media player for animation/comic collections.\n"
                   "Can also be used to specify custom arguments, to the exe or to a wrapper.",
        .button = "Configure",
        .disabled = gui_ui_side_bar_todo,
    },

    SIDE_BAR_GROUP("Downloads"),
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Downloads folder:",
        .tooltip = "Where downloads will be saved to. Currently, only F95zone Donor DDL downloads "
                   "are supported in F95Checker, but this setting is also used for saving RPDL "
                   "torrent files.\n"
                   "This setting is OS dependent, it has different values for different operating "
                   "systems you use F95Checker on.\n\n"
                   "For other download types, you may want to consider a download manager like "
                   "JDownloader2, and configure it to monitor the clipboard: then you will be able "
                   "to copy links and have them automatically download in your external download "
                   "manager.",
        .button = "Choose",
        .action = gui_ui_side_bar_downloads_dir_choose,
    },
    {
        .type = SIDE_BAR_ROW_INFO,
        .label = mdi_folder_outline,
        .info = gui_ui_side_bar_downloads_dir,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, downloads_extract),
        .label = "Extract downloads:",
        .tooltip = "Whether to extract downloads, if they are archives. Currently, only F95zone "
                   "Donor DDL downloads are supported in F95Checker.",
    },
};
SIDE_BAR_SECTION(side_bar_files, "Files", rows);
