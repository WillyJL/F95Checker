#include "ini.h"

#define PFX "Gui"

#define GUI_INI_MAIN_WINDOW "[Window][" PLAT_APP_NAME "]\n"

static plat_path_t* gui_ini_path(gui_t* gui) {
    plat_path_t* path = plat_path_dup(gui->app->data_dir);
    plat_path_join(path, GUI_INI_FILE_NAME);
    return path;
}

void gui_ini_read(gui_t* gui, m_string_t ini) {
    plat_path_t* path = gui_ini_path(gui);
    if(!plat_path_is_file(path) || !plat_path_read_text(path, ini)) {
        m_string_reset(ini);
    }
    plat_path_free(path);
}

void gui_ini_save(gui_t* gui) {
    m_string_t ini;
    m_string_init_set(ini, ImGui_SaveIniSettingsToMemory(NULL));
    gui->io->WantSaveIniSettings = false;
    // Dear ImGui only knows the position inside our window, so like Python add the one on screen
    gui_ini_add_point(ini, "ScreenPos", gui->window_state.screen_pos);

    plat_path_t* path = gui_ini_path(gui);
    if(!plat_path_write_text(path, ini)) {
        PLAT_LOG_E(PFX, "Failed saving %s", plat_path_cstr(path));
    }
    plat_path_free(path);
    m_string_clear(ini);
}

// Start of the main window's values, NULL if it has no section
static const char* gui_ini_main_window(const m_string_t ini) {
    const char* text = m_string_get_cstr(ini);
    const char* section = strstr(text, GUI_INI_MAIN_WINDOW);
    if(section == NULL || (section != text && section[-1] != '\n')) return NULL;
    return section + strlen(GUI_INI_MAIN_WINDOW);
}

bool gui_ini_get_point(const m_string_t ini, const char* key, SDL_Point* point) {
    const char* line = gui_ini_main_window(ini);
    const size_t key_len = strlen(key);
    // Sections end with an empty line
    while(line != NULL && *line != '\0' && *line != '\n' && *line != '[') {
        if(strncmp(line, key, key_len) == 0 && line[key_len] == '=') {
            SDL_Point value;
            if(sscanf(line + key_len + 1, "%d,%d", &value.x, &value.y) != 2) return false;
            *point = value;
            return true;
        }
        line = strchr(line, '\n');
        if(line != NULL) line++;
    }
    return false;
}

void gui_ini_add_point(m_string_t ini, const char* key, SDL_Point point) {
    const char* values = gui_ini_main_window(ini);
    if(values == NULL) return;
    const size_t offset = values - m_string_get_cstr(ini);

    m_string_t result;
    m_string_init(result);
    m_string_set_n(result, ini, 0, offset);
    m_string_cat_printf(result, "%s=%d,%d\n", key, point.x, point.y);
    m_string_cat_cstr(result, m_string_get_cstr(ini) + offset);
    m_string_move(ini, result);
}
