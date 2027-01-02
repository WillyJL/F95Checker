#include "ini.h"

#include <plat/_plat_app.h>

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
    // Unlike Python the size to open with is the one before maximizing, which is remembered on
    // its own
    if(gui->window_state.windowed_size.x > 0 && gui->window_state.windowed_size.y > 0) {
        gui_ini_add_point(ini, "Size", gui->window_state.windowed_size);
    }
    gui_ini_add_int(ini, "Maximized", gui->window_state.maximized);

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

// Start of the value of key in the main window's values, NULL if it isn't there
static const char* gui_ini_find(const m_string_t ini, const char* key) {
    const char* line = gui_ini_main_window(ini);
    const size_t key_len = strlen(key);
    // Sections end with an empty line
    while(line != NULL && *line != '\0' && *line != '\n' && *line != '[') {
        if(strncmp(line, key, key_len) == 0 && line[key_len] == '=') {
            return line + key_len + 1;
        }
        line = strchr(line, '\n');
        if(line != NULL) line++;
    }
    return NULL;
}

bool gui_ini_get_point(const m_string_t ini, const char* key, SDL_Point* point) {
    const char* value = gui_ini_find(ini, key);
    SDL_Point result;
    if(value == NULL || sscanf(value, "%d,%d", &result.x, &result.y) != 2) return false;
    *point = result;
    return true;
}

bool gui_ini_get_int(const m_string_t ini, const char* key, int32_t* number) {
    const char* value = gui_ini_find(ini, key);
    int32_t result;
    if(value == NULL || sscanf(value, "%" SCNd32, &result) != 1) return false;
    *number = result;
    return true;
}

static void gui_ini_add_line(m_string_t ini, const char* key, const char* value) {
    const char* values = gui_ini_main_window(ini);
    if(values == NULL) return;
    // Replaces the one already there
    const char* existing = gui_ini_find(ini, key);
    const size_t offset = existing != NULL ?
                              (size_t)(existing - m_string_get_cstr(ini)) - strlen(key) - 1 :
                              (size_t)(values - m_string_get_cstr(ini));
    const char* rest = m_string_get_cstr(ini) + offset;
    if(existing != NULL) {
        const char* end = strchr(existing, '\n');
        rest = end != NULL ? end + 1 : existing + strlen(existing);
    }

    m_string_t result;
    m_string_init(result);
    m_string_set_n(result, ini, 0, offset);
    m_string_cat_printf(result, "%s=%s\n", key, value);
    m_string_cat_cstr(result, rest);
    m_string_move(ini, result);
}

void gui_ini_add_point(m_string_t ini, const char* key, SDL_Point point) {
    char value[32];
    snprintf(value, sizeof(value), "%d,%d", point.x, point.y);
    gui_ini_add_line(ini, key, value);
}

void gui_ini_add_int(m_string_t ini, const char* key, int32_t number) {
    char value[16];
    snprintf(value, sizeof(value), "%" PRId32, number);
    gui_ini_add_line(ini, key, value);
}

// Dear ImGui before 1.91.6 used the usual CRC32 table instead of CRC32C, and before 1.92.6 it
// kept hashing the "###" after resetting to the seed
static ImGuiID gui_ini_python_hash(const char* str, ImGuiID seed) {
    const uint32_t start = ~seed;
    uint32_t crc = start;
    for(const char* c = str; *c != '\0'; c++) {
        if(c[0] == '#' && c[1] == '#' && c[2] == '#') {
            crc = start;
        }
        crc ^= (uint8_t)*c;
        for(int32_t bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xEDB88320 : 0);
        }
    }
    return ~crc;
}

ImGuiID gui_ini_python_main_frame_id(const char* name) {
    const ImGuiID window_id = gui_ini_python_hash("F95Checker", 0);
    char child[64];
    snprintf(
        child,
        sizeof(child),
        "F95Checker/###main_frame_%08X",
        gui_ini_python_hash("###main_frame", window_id));
    return gui_ini_python_hash(name, gui_ini_python_hash(child, 0));
}
