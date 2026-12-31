#pragma once

#include <plat/plat.h>

#include "types/msgbox.h"

typedef struct gui_t gui_t;

typedef struct {
    // Must outlive the popup
    const char* text;
    // Can be NULL, the popup is closed after any button is clicked
    void (*func)(gui_t* gui, void* ctx);
    // Not owned, usually the context of the popup or part of it
    void* ctx;
} gui_popup_button_t;
#define M_OPL_gui_popup_button_t() M_POD_OPLIST

M_ARRAY_DEF(gui_popup_button_array, gui_popup_button_t, M_OPL_gui_popup_button_t())
#define M_OPL_gui_popup_button_array_t() \
    M_ARRAY_OPLIST(gui_popup_button_array, M_OPL_gui_popup_button_t())

typedef struct {
    const char* title;
    // Only one popup with the same id can exist, pushing another replaces it. NULL if not needed.
    const char* id;
    // Returns true to close the popup
    bool (*content)(gui_t* gui, void* ctx);
    void* ctx;
    // Can be NULL, called once the popup is gone
    void (*ctx_free)(void* ctx);
    // Can be NULL, called when the user closes it, not when it's replaced or closed by the app
    void (*on_close)(gui_t* gui, void* ctx);
    const gui_popup_button_t* buttons;
    size_t buttons_count;
    // Can be NULL, text left of the buttons, must outlive the popup
    const char* footer;
    // Has a close button in the title bar
    bool closable;
    // Closes with escape or by clicking outside of it
    bool weak;
    // As tall as popups can be, so content doesn't shift when it changes
    bool full_height;
    // Can be NULL to fit the content, otherwise the window's width
    float32_t (*width)(gui_t* gui);
} gui_popup_params_t;

typedef struct {
    m_string_t label;
    m_string_t id;
    bool (*content)(gui_t* gui, void* ctx);
    void* ctx;
    void (*ctx_free)(void* ctx);
    void (*on_close)(gui_t* gui, void* ctx);
    gui_popup_button_array_t buttons;
    const char* footer;
    bool closable;
    bool weak;
    bool full_height;
    float32_t (*width)(gui_t* gui);
    // Freed only after drawing all popups, they can be closed from their own or another's callbacks
    bool closed;
} gui_popup_t;

M_LIST_DUALF_DEF(gui_popup_ptr_list, gui_popup_t*, M_PTR_OPLIST)
#define M_OPL_gui_popup_ptr_list_t() M_LIST_DUALF_OPLIST(gui_popup_ptr_list, M_PTR_OPLIST)

// Opens on top of all others
void gui_ui_popup_push(gui_t* gui, const gui_popup_params_t* params);
void gui_ui_popup_close(gui_t* gui, const char* id);
bool gui_ui_popup_is_open(gui_t* gui, const char* id);
// The id after ### stays the same, so ImGui keeps it as the same window
void gui_ui_popup_set_title(gui_t* gui, const char* id, const char* title);

// Takes ownership of msgbox and ctx. With no buttons it gets an Ok button.
void gui_ui_msgbox_push(
    gui_t* gui,
    msgbox_t* msgbox,
    const gui_popup_button_t* buttons,
    size_t buttons_count,
    void* ctx,
    void (*ctx_free)(void* ctx));
// Replaces the popup with the same id, like gui_ui_popup_push()
void gui_ui_msgbox_push_id(
    gui_t* gui,
    const char* id,
    msgbox_t* msgbox,
    const gui_popup_button_t* buttons,
    size_t buttons_count,
    void* ctx,
    void (*ctx_free)(void* ctx));

void gui_ui_popups_init(gui_t* gui);
void gui_ui_popups(gui_t* gui);
void gui_ui_popups_free(gui_t* gui);
