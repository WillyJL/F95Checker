#pragma once

#include <plat/plat.h>

#include "../../gui.h"

M_TUPLE_DEF2(gui_file_entry, (name, m_string_t), (dir, bool))
#define M_OPL_gui_file_entry_t() M_TUPLE_OPLIST(gui_file_entry, M_OPL_m_string_t(), M_BOOL_OPLIST)
M_ARRAY_DEF(gui_file_entry_array, gui_file_entry_t)
#define M_OPL_gui_file_entry_array_t() \
    M_ARRAY_OPLIST(gui_file_entry_array, M_OPL_gui_file_entry_t())

typedef struct {
    // Absolute, where the listing is from
    m_string_t dir;
    // Folders first, then by name ignoring case
    gui_file_entry_array_t entries;
    // The folder couldn't be listed
    bool error;
    // Drive roots that exist, only on Windows
    m_string_list_t drives;
} gui_file_listing_t;

void gui_file_listing_init(gui_file_listing_t* listing);
void gui_file_listing_clear(gui_file_listing_t* listing);

// Blocking. Lists the requested folder, or the folder of a requested file. Relative paths are from
// the working directory. When the request isn't a folder or a file, lists current instead, or the
// working directory if current is NULL or empty. Like Python.
void gui_file_listing_load(gui_file_listing_t* listing, const char* requested, const char* current);

// Name contains filter ignoring case
bool gui_file_picker_filter_match(const char* name, const char* filter);

typedef struct gui_file_picker_t {
    gui_t* gui;
    bool dir_picker;
    void (*callback)(gui_t* gui, const char* path, int32_t button, void* ctx);
    void* ctx;
    void (*ctx_free)(void* ctx);
    m_string_list_t buttons;

    gui_file_listing_t listing;
    // What the location bar shows, reset when going somewhere else
    m_string_t location;
    m_string_t filter;
    // Name of the selected entry, empty for none
    m_string_t selected;
    // Listing being loaded, NULL if none
    job_t* job;
    float32_t elapsed;
    // Dropped on the window, picked on the next frame
    m_string_t dropped;
    bool reported;
} gui_file_picker_t;

// Lists in the background, cancelling any listing still loading. Going somewhere else rather than
// refreshing resets the filter and selection.
void gui_file_picker_load(gui_file_picker_t* picker, const char* requested, bool go);
