#pragma once

#include "gui.h"

typedef enum : uint8_t {
    GUI_NOTIFY_MSGBOX_SHOW,
    GUI_NOTIFY_MSGBOX_NOTIFY,
    // Temporary errors aren't worth seeing later
    GUI_NOTIFY_MSGBOX_DROP,
} gui_notify_msgbox_t;

// What to do with a message box while the window is hidden or unfocused, like Python's push_popup()
gui_notify_msgbox_t gui_notify_msgbox_action(
    msgbox_level_t level,
    const char* title,
    bool hidden,
    bool focused);

// Like Python, desktop notifications are only sent while the window is hidden or unfocused
bool gui_notify_wanted(gui_t* gui);
bool gui_notify_hidden(gui_t* gui);

// With a View button, clicking either shows the window like Python. Icon is a path or icon theme
// name, NULL for the app icon. Buttons go before it like Python and don't show the window, their
// func gets the button's ctx. ctx is freed with ctx_free, which can be NULL, once the notification
// is pushed out by newer ones or the notifications are freed.
void gui_notify(
    gui_t* gui,
    const char* title,
    const char* body,
    const char* icon,
    const char* image,
    const gui_popup_button_t* buttons,
    size_t buttons_count,
    void* ctx,
    void (*ctx_free)(void* ctx));

// Notification servers squish images to a square, so the banner is the center square of the cover,
// cropped on a job and written to a temporary file. Sent without a banner if it can't be.
void gui_notify_with_banner(gui_t* gui, const char* title, const char* body, const char* cover);
// The center square of the cover as a PNG at out, false with the error if it can't be
bool gui_notify_crop_banner(const char* cover, const char* out, m_string_ptr error);

// Text of the notification about updates, like Python
void gui_notify_updates_text(size_t count, m_string_ptr out);

void gui_notify_free(gui_t* gui);
