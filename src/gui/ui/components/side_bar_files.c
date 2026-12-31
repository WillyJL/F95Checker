#include "_side_bar.h"

#include "wine/wine.h"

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

typedef struct {
    // Edited here, it's a path in the settings
    m_string_t prefixes_dir;
} gui_exe_wrappers_t;

static void gui_ui_exe_wrappers_free(void* ctx) {
    gui_exe_wrappers_t* wrappers = ctx;
    m_string_clear(wrappers->prefixes_dir);
    free(wrappers);
}

static void gui_ui_exe_wrappers_wine(gui_t* gui, gui_exe_wrappers_t* wrappers) {
    app_t* app = gui->app;
    settings_t* settings = app->settings;
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_PushFont(gui->fonts.bold);
    ImGui_TextUnformatted("Wine/Proton runners");
    ImGui_PopFont();
    ImGui_TextUnformatted(
        "Run games through a compatibility runner instead of leaving Windows builds to the system\n"
        "wine. By default F95Checker will also specify separate prefixes for each engine.");
    ImGui_Spacing();

    ImGui_AlignTextToFramePadding();
    if(app->wine_refresh != NULL) {
        ImGui_TextUnformatted("Looking for runners...");
    } else {
        ImGui_Text("Runners found: %zu", wine_runner_array_size(app->wine_runners));
    }
    ImGui_SameLine();
    ImGui_BeginDisabled(app->wine_refresh != NULL);
    if(ImGui_Button(mdi_reload_alert " Rescan")) {
        app_wine_refresh(app);
    }
    ImGui_EndDisabled();

    m_string_list_ptr extra_dirs = settings->wine_extra_runners_dirs[PLAT_OS];
    ImGui_AlignTextToFramePadding();
    ImGui_TextUnformatted("Extra runner folders:");
    ImGui_SameLine();
    gui_ui_hover_text(
        gui,
        "Only needed if a Steam install or a set of runners lives somewhere\n"
        "unusual (eg Heroic, Lutris...). Steam's own libraries, including ones\n"
        "on other drives, are already found on their own.\n"
        "\n"
        "Accepts either a Steam installation or a folder holding runners.",
        NULL,
        false);
    ImGui_SameLine();
    if(ImGui_Button(mdi_plus)) {
        m_string_list_push_back_new(extra_dirs);
        app_setting_changed(app, DB_SETTINGS_COLUMN_wine_extra_runners_dirs);
    }
    // Python lists them newest first
    const size_t count = m_string_list_size(extra_dirs);
    m_string_t** dirs = malloc(MAX(count, 1) * sizeof(m_string_t*));
    size_t i = 0;
    for each(m_string_t*, dir, m_string_list_t, extra_dirs) {
        dirs[i++] = dir;
    }
    m_string_t* removed = NULL;
    for(i = count; i-- > 0;) {
        ImGui_PushIDInt((int32_t)i);
        if(ImGui_Button(mdi_trash_can_outline)) {
            removed = dirs[i];
        }
        ImGui_SameLine();
        ImGui_SetNextItemWidth(-FLT_MIN);
        if(gui_ui_input_text(
               gui,
               "###wine_extra_runners_dir",
               "A Steam install or runner folder found elsewhere",
               *dirs[i],
               ImGuiInputTextFlags_None)) {
            app_setting_changed(app, DB_SETTINGS_COLUMN_wine_extra_runners_dirs);
        }
        ImGui_PopID();
    }
    free(dirs);
    if(removed != NULL) {
        m_string_list_it_t it;
        for(m_string_list_it(it, extra_dirs); !m_string_list_end_p(it); m_string_list_next(it)) {
            if(m_string_list_ref(it) == removed) {
                m_string_list_remove(extra_dirs, it);
                break;
            }
        }
        app_setting_changed(app, DB_SETTINGS_COLUMN_wine_extra_runners_dirs);
    }

    ImGui_Spacing();
    ImGui_AlignTextToFramePadding();
    ImGui_TextUnformatted("Prefixes folder:");
    ImGui_SameLine();
    gui_ui_hover_text(
        gui,
        "Where Wine/Proton keep their files, this is also where saves will (usually) be buried.\n"
        "These reach hundreds of MB each, so somewhere with room is worth picking.\n"
        "\n"
        "F95Checker will default to a separate prefix for each engine/type that is configured\n"
        "below to use a Wine/Proton runner.\n"
        "\n"
        "Only applies to commands filled in after changing it.",
        NULL,
        false);
    ImGui_SameLine();
    m_string_t default_root;
    m_string_init(default_root);
    wine_prefix_root(NULL, plat_path_cstr(app->data_dir), default_root);
    ImGui_SetNextItemWidth(-FLT_MIN);
    if(gui_ui_input_text(
           gui,
           "###wine_prefixes_dir",
           m_string_get_cstr(default_root),
           wrappers->prefixes_dir,
           ImGuiInputTextFlags_None)) {
        plat_path_set(
            settings->wine_prefixes_dir[PLAT_OS],
            m_string_get_cstr(wrappers->prefixes_dir));
        app_setting_changed(app, DB_SETTINGS_COLUMN_wine_prefixes_dir);
    }
    m_string_clear(default_root);
}

static void gui_ui_exe_wrapper_type(gui_t* gui, game_type_t type) {
    app_t* app = gui->app;
    m_string_ptr current = app->settings->default_launch_wrapper[PLAT_OS][type];
    // Empty is None, Python can also keep an empty Custom one
    const bool custom = !m_string_empty_p(current);
    const char* wine_match = wine_is_supported() ?
                                 wine_match_runner(app->wine_runners, m_string_get_cstr(current)) :
                                 NULL;

    ImGui_PushIDInt(type);
    gui_ui_framed_text_begin(gui, game_type[type].color, false);
    ImGui_SmallButton(game_type[type].name);
    gui_ui_framed_text_end(gui, false);
    ImGui_SameLine();
    const float32_t column_x = ImGui_GetCursorPosX();
    ImGui_SetNextItemWidth(gui_ui_size(gui, 240.0f));
    const char* preview = wine_match != NULL ? wine_match : custom ? "Custom" : "None";
    bool changed = false;
    if(ImGui_BeginCombo("###wrapper", preview, ImGuiComboFlags_None)) {
        if(ImGui_SelectableEx("None", !custom, 0, (ImVec2){})) {
            m_string_reset(current);
            changed = true;
        }
        if(ImGui_SelectableEx("Custom", custom && wine_match == NULL, 0, (ImVec2){})) {
            m_string_set(current, "%command%");
            changed = true;
        }
        for each(wine_runner_t*, runner, wine_runner_array_t, app->wine_runners) {
            const char* name = m_string_get_cstr((*runner)->name);
            const bool selected = wine_match != NULL && strcmp(name, wine_match) == 0;
            if(ImGui_SelectableEx(name, selected, 0, (ImVec2){})) {
                app_wine_wrapper(app, runner, game_type[type].name, current);
                changed = true;
            }
        }
        ImGui_EndCombo();
    }
    if(!m_string_empty_p(current)) {
        ImGui_SetCursorPosX(column_x);
        ImGui_AlignTextToFramePadding();
        ImGui_SetNextItemWidth(-FLT_MIN);
        changed |= gui_ui_input_text(
            gui,
            "###wrapper_text",
            NULL,
            current,
            ImGuiInputTextFlags_None);
    }
    if(changed) {
        app_setting_changed(app, DB_SETTINGS_COLUMN_default_launch_wrapper);
    }
    ImGui_PopID();
}

static bool gui_ui_exe_wrappers_content(gui_t* gui, void* ctx) {
    ImGui_TextUnformatted(
        "Customize how executables are launched by default for each game engine / media type.\n"
        "Useful for specifying custom ways to open them, like Wine/Proton for Windows games\n"
        "on Linux/macOS or a media player for animation/comic collections.\n"
        "Can also be used to specify custom arguments, to the exe or to a wrapper.\n"
        "\n"
        "Use %command% to substitute in the executable path, for example:\n"
        "- VLC.exe -LZ %command%\n"
        "- %command% -dx12\n"
        "- env WINEPREFIX=/path/to/prefix wine %command%\n"
        "\n"
        "Each engine/type can have a wrapper configured for it below, and individual games can\n"
        "have it overridden from their info panel.");
    if(wine_is_supported()) {
        gui_ui_exe_wrappers_wine(gui, ctx);
    }

    game_category_t category = 0;
    for(size_t i = 0; i < game_types_ordered_count; i++) {
        const game_type_t type = game_types_ordered[i];
        if(game_type[type].category == GAME_CATEGORY_MISC) continue;
        if(game_type[type].category != category) {
            category = game_type[type].category;
            ImGui_Spacing();
            ImGui_Spacing();
            ImGui_PushFont(gui->fonts.bold);
            ImGui_TextUnformatted(game_category_name[category]);
            ImGui_PopFont();
        }
        gui_ui_exe_wrapper_type(gui, type);
    }
    return false;
}

static void gui_ui_side_bar_exe_wrappers(gui_t* gui) {
    if(wine_is_supported() && !gui->app->wine_loaded) {
        app_wine_refresh(gui->app);
    }
    gui_exe_wrappers_t* wrappers = malloc(sizeof(gui_exe_wrappers_t));
    plat_path_t* prefixes_dir = gui->app->settings->wine_prefixes_dir[PLAT_OS];
    m_string_init_set(
        wrappers->prefixes_dir,
        prefixes_dir != NULL ? plat_path_cstr(prefixes_dir) : "");
    static const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Done"},
    };
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "Exe wrappers",
            .id = "exe_wrappers",
            .content = gui_ui_exe_wrappers_content,
            .ctx = wrappers,
            .ctx_free = gui_ui_exe_wrappers_free,
            .buttons = buttons,
            .buttons_count = ARRAY_LEN(buttons),
            .closable = true,
            .weak = true,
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
    {
        .type = SIDE_BAR_ROW_BUTTON,
        .label = "Exe wrappers:",
        .tooltip = "Customize how executables are launched by default for each game engine / media "
                   "type.\n"
                   "Useful for specifying custom ways to open them, like Wine/Proton for Windows "
                   "games on Linux/macOS or a media player for animation/comic collections.\n"
                   "Can also be used to specify custom arguments, to the exe or to a wrapper.",
        .button = "Configure",
        .action = gui_ui_side_bar_exe_wrappers,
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
