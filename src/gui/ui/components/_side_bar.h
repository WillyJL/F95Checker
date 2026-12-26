#pragma once

#include "../_ui.h"

#include <stddef.h>

typedef enum : uint8_t {
    // Subheading, label is the title
    SIDE_BAR_ROW_GROUP,
    SIDE_BAR_ROW_CHECKBOX,
    SIDE_BAR_ROW_DRAG_INT,
    SIDE_BAR_ROW_DRAG_FLOAT,
    SIDE_BAR_ROW_COLOR,
    SIDE_BAR_ROW_TEXT,
    // Button with the button text, action on click
    SIDE_BAR_ROW_BUTTON,
    // Draw draws the control on the right
    SIDE_BAR_ROW_CUSTOM,
    // Label followed by the info text, no control
    SIDE_BAR_ROW_INFO,
    // Draw draws across the full width, label is only for search
    SIDE_BAR_ROW_WIDE,
} side_bar_row_type_t;

// A row of the settings, with a label on the left and the control on the right
typedef struct {
    side_bar_row_type_t type;
    const char* label;
    // Can be NULL, also searched
    const char* tooltip;
    // The setting changed by the row, see SIDE_BAR_SETTING()
    const char* id;
    size_t offset;
    db_settings_column_t column;
    // Drags, NULL format for the default
    float32_t speed;
    float32_t min;
    float32_t max;
    const char* format;
    // Text inputs
    const char* hint;
    ImGuiInputTextFlags flags;
    // Text rows have icons in their context menu
    bool icons;
    const char* button;
    void (*draw)(gui_t* gui);
    void (*info)(gui_t* gui, m_string_ptr out);
    // After the setting is saved, or when the button is clicked
    void (*action)(gui_t* gui);
    bool (*disabled)(gui_t* gui);
    bool (*hidden)(gui_t* gui);
} side_bar_row_t;

typedef struct {
    const char* name;
    const side_bar_row_t* rows;
    size_t rows_count;
} side_bar_section_t;

#define SIDE_BAR_SECTION(var, title, rows_array) \
    const side_bar_section_t var = {             \
        .name = (title),                         \
        .rows = (rows_array),                    \
        .rows_count = ARRAY_LEN(rows_array),     \
    }
#define SIDE_BAR_GROUP(title) {.type = SIDE_BAR_ROW_GROUP, .label = (title)}
#define SIDE_BAR_SETTING(row_type, name)                                         \
    .type = (row_type), .id = "###" #name, .offset = offsetof(settings_t, name), \
    .column = DB_SETTINGS_COLUMN_##name

// In the order they are shown
extern const side_bar_section_t* const side_bar_sections[];
extern const size_t side_bar_sections_count;

extern const side_bar_section_t side_bar_library;
extern const side_bar_section_t side_bar_labels;
extern const side_bar_section_t side_bar_interface;
extern const side_bar_section_t side_bar_images;
extern const side_bar_section_t side_bar_refresh;
extern const side_bar_section_t side_bar_background;
extern const side_bar_section_t side_bar_network;
extern const side_bar_section_t side_bar_browser;
extern const side_bar_section_t side_bar_files;
extern const side_bar_section_t side_bar_data;

float32_t gui_ui_side_bar_right_width(gui_t* gui);
// Whether each word of the query is in one of the texts, ignoring case. Texts can be NULL.
bool gui_ui_side_bar_search_match(const char* query, const char* const* texts, size_t count);
// Python's list of donor DDL downloads, below the settings
void gui_ui_side_bar_downloads(gui_t* gui);
