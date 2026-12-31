#include "notify.h"

#include "window.h"

#include <icons/icons.h>
#include <SDL3_image/SDL_image.h>

#include "notify/notify.h"

#define PFX "Gui"

// Python's timeout
#define GUI_NOTIFY_TIMEOUT_MS (5000)

// Taken from Python's modules/utils.py
static const char* const gui_notify_temporary_errors[] = {
    "Cloudflare captcha",
    "Server downtime",
    "F95zone forum error",
    "F95zone API error",
    "Rate limit",
    "Login expired",
};

gui_notify_msgbox_t gui_notify_msgbox_action(
    msgbox_level_t level,
    const char* title,
    bool hidden,
    bool focused) {
    if(!hidden && focused) return GUI_NOTIFY_MSGBOX_SHOW;
    if(level != MSGBOX_LEVEL_WARN && level != MSGBOX_LEVEL_ERROR) return GUI_NOTIFY_MSGBOX_SHOW;
    for(size_t i = 0; hidden && i < ARRAY_LEN(gui_notify_temporary_errors); i++) {
        if(strcmp(title, gui_notify_temporary_errors[i]) == 0) return GUI_NOTIFY_MSGBOX_DROP;
    }
    return GUI_NOTIFY_MSGBOX_NOTIFY;
}

bool gui_notify_hidden(gui_t* gui) {
    return gui->window != NULL && (SDL_GetWindowFlags(gui->window) & SDL_WINDOW_HIDDEN) != 0;
}

bool gui_notify_wanted(gui_t* gui) {
    // Tests have no window
    if(gui->window == NULL) return false;
    return gui_notify_hidden(gui) ||
           (SDL_GetWindowFlags(gui->window) & SDL_WINDOW_INPUT_FOCUS) == 0;
}

void gui_notify_updates_text(size_t count, m_string_ptr out) {
    m_string_printf(
        out,
        "%zu item%s in your library %s received updates!",
        count,
        count == 1 ? "" : "s",
        count == 1 ? "has" : "have");
}

static void gui_notify_clicked(void* ctx, const char* action) {
    gui_t* gui = ctx;
    PLAT_LOG_D(PFX, "Notification action '%s'", action);
    gui_window_show(gui);
}

// Python passes its icon.png, this one only has its pixels embedded
static void gui_notify_write_icon(gui_t* gui) {
    const char* tmp = getenv("TMPDIR");
    m_string_printf(
        gui->notify_icon,
        "%s/f95checker-icon.png",
        tmp != NULL && tmp[0] != '\0' ? tmp : "/tmp");
    SDL_Surface* surface = SDL_CreateSurfaceFrom(
        (int)icon_icon_width,
        (int)icon_icon_height,
        SDL_PIXELFORMAT_ABGR8888,
        (void*)(uintptr_t)icon_icon_pixels,
        (int)icon_icon_width * 4);
    if(surface == NULL || !IMG_SavePNG(surface, m_string_get_cstr(gui->notify_icon))) {
        PLAT_LOG_W(PFX, "Can't write notification icon: %s", SDL_GetError());
        m_string_reset(gui->notify_icon);
    }
    SDL_DestroySurface(surface);
}

void gui_notify(
    gui_t* gui,
    const char* title,
    const char* body,
    const char* icon,
    const char* image) {
    const char* bus = gui->app->notify_bus;
    if(bus != NULL && bus[0] == '\0') return;
    if(gui->notify == NULL) {
        if(gui->notify_unavailable) return;
        gui->notify = notify_init(bus);
        gui->notify_unavailable = gui->notify == NULL;
        if(gui->notify == NULL) return;
        m_string_init(gui->notify_icon);
        gui_notify_write_icon(gui);
    }
    // Clicking the notification itself is the default action
    static const char* const actions[][2] = {{"default", ""}, {"view", "View"}};
    notify_send(
        gui->notify,
        &(notify_params_t){
            .title = title,
            .body = body,
            .icon = icon != NULL ? icon : m_string_get_cstr(gui->notify_icon),
            .image_path = image,
            .actions = actions,
            .actions_count = ARRAY_LEN(actions),
            .timeout_ms = GUI_NOTIFY_TIMEOUT_MS,
            .callback = gui_notify_clicked,
            .ctx = gui,
        });
}

void gui_notify_free(gui_t* gui) {
    if(gui->notify == NULL) return;
    notify_free(gui->notify);
    gui->notify = NULL;
    m_string_clear(gui->notify_icon);
}
