#include "notify.h"

#include "window.h"

#include <icons/icons.h>
#include <inttypes.h>
#include <SDL3_image/SDL_image.h>

#include "images/decode.h"
#include "jobs/jobs.h"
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

typedef struct gui_notify_sent_t {
    uint32_t id;
    // Only func and ctx are used once sent
    gui_popup_button_array_t buttons;
    void* ctx;
    void (*ctx_free)(void* ctx);
} gui_notify_sent_t;

static void gui_notify_sent_free(gui_notify_sent_t* sent) {
    if(sent == NULL) return;
    if(sent->ctx_free != NULL) sent->ctx_free(sent->ctx);
    gui_popup_button_array_clear(sent->buttons);
    free(sent);
}

// Key of a button, which points to it without the notification library keeping anything for it
#define GUI_NOTIFY_BUTTON "button %" PRIu32 " %zu"

static void gui_notify_clicked(void* ctx, const char* action) {
    gui_t* gui = ctx;
    PLAT_LOG_D(PFX, "Notification action '%s'", action);
    uint32_t id;
    size_t index;
    if(sscanf(action, GUI_NOTIFY_BUTTON, &id, &index) != 2) {
        gui_window_show(gui);
        return;
    }
    const gui_notify_sent_t* sent = gui->notify_sent[id % ARRAY_LEN(gui->notify_sent)];
    if(sent == NULL || sent->id != id || index >= gui_popup_button_array_size(sent->buttons)) {
        PLAT_LOG_D(PFX, "Notification button is gone");
        return;
    }
    const gui_popup_button_t* button = gui_popup_button_array_cget(sent->buttons, index);
    if(button->func != NULL) button->func(gui, button->ctx);
}

// Where the notification server can read files written for it
static void gui_notify_tmp_path(const char* name, m_string_ptr out) {
    const char* tmp = getenv("TMPDIR");
    m_string_printf(out, "%s/%s", tmp != NULL && tmp[0] != '\0' ? tmp : "/tmp", name);
}

// Python passes its icon.png, this one only has its pixels embedded
static void gui_notify_write_icon(gui_t* gui) {
    gui_notify_tmp_path("f95checker-icon.png", gui->notify_icon);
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
    const char* image,
    const gui_popup_button_t* buttons,
    size_t buttons_count,
    void* ctx,
    void (*ctx_free)(void* ctx)) {
    const char* bus = gui->app->notify_bus;
    if(gui->notify == NULL && !gui->notify_unavailable && (bus == NULL || bus[0] != '\0')) {
        gui->notify = notify_init(bus);
        gui->notify_unavailable = gui->notify == NULL;
        if(gui->notify != NULL) {
            m_string_init(gui->notify_icon);
            gui_notify_write_icon(gui);
        }
    }
    if(gui->notify == NULL) {
        if(ctx_free != NULL) ctx_free(ctx);
        return;
    }

    gui_notify_sent_t* sent = malloc(sizeof(gui_notify_sent_t));
    sent->id = ++gui->notify_sent_id;
    gui_popup_button_array_init(sent->buttons);
    sent->ctx = ctx;
    sent->ctx_free = ctx_free;
    gui_notify_sent_t** slot = &gui->notify_sent[sent->id % ARRAY_LEN(gui->notify_sent)];
    gui_notify_sent_free(*slot);
    *slot = sent;

    // Clicking the notification itself is the default action
    const size_t count = buttons_count + 2;
    const char*(*actions)[2] = malloc(sizeof(*actions) * count);
    m_string_t* keys = malloc(sizeof(m_string_t) * buttons_count);
    for(size_t i = 0; i < buttons_count; i++) {
        gui_popup_button_array_push_back(sent->buttons, buttons[i]);
        m_string_init_printf(keys[i], GUI_NOTIFY_BUTTON, sent->id, i);
        actions[i][0] = m_string_get_cstr(keys[i]);
        actions[i][1] = buttons[i].text;
    }
    actions[buttons_count][0] = "default";
    actions[buttons_count][1] = "";
    actions[buttons_count + 1][0] = "view";
    actions[buttons_count + 1][1] = "View";
    notify_send(
        gui->notify,
        &(notify_params_t){
            .title = title,
            .body = body,
            .icon = icon != NULL ? icon : m_string_get_cstr(gui->notify_icon),
            .image_path = image,
            .actions = (const char* const(*)[2])actions,
            .actions_count = count,
            .timeout_ms = GUI_NOTIFY_TIMEOUT_MS,
            .callback = gui_notify_clicked,
            .ctx = gui,
        });
    for(size_t i = 0; i < buttons_count; i++) {
        m_string_clear(keys[i]);
    }
    free(keys);
    free(actions);
}

bool gui_notify_crop_banner(const char* cover, const char* out, m_string_ptr error) {
    images_frames_t frames;
    if(!images_decode(cover, false, NULL, &frames, error)) return false;
    const uint32_t side = MIN(frames.width, frames.height);
    const uint32_t x = (frames.width - side) / 2;
    const uint32_t y = (frames.height - side) / 2;
    const size_t pitch = (size_t)frames.width * 4;
    SDL_Surface* surface = SDL_CreateSurfaceFrom(
        (int)side,
        (int)side,
        SDL_PIXELFORMAT_RGBA32,
        frames.frames[0] + (size_t)y * pitch + (size_t)x * 4,
        (int)pitch);
    const bool saved = surface != NULL && IMG_SavePNG(surface, out);
    if(!saved) {
        m_string_set_cstr(error, SDL_GetError());
    }
    SDL_DestroySurface(surface);
    images_frames_free(&frames);
    return saved;
}

typedef struct {
    gui_t* gui;
    m_string_t title;
    m_string_t body;
    m_string_t cover;
    m_string_t banner;
    bool cropped;
} gui_notify_banner_t;

static void gui_notify_banner_work(job_t* job, void* ctx) {
    UNUSED(job);
    gui_notify_banner_t* banner = ctx;
    m_string_t error;
    m_string_init(error);
    banner->cropped = gui_notify_crop_banner(
        m_string_get_cstr(banner->cover),
        m_string_get_cstr(banner->banner),
        error);
    if(!banner->cropped) {
        PLAT_LOG_W(PFX, "Can't crop notification banner: %s", m_string_get_cstr(error));
    }
    m_string_clear(error);
}

static void gui_notify_banner_done(void* ctx, bool cancelled) {
    gui_notify_banner_t* banner = ctx;
    if(!cancelled) {
        // Still sent without it
        gui_notify(
            banner->gui,
            m_string_get_cstr(banner->title),
            m_string_get_cstr(banner->body),
            NULL,
            banner->cropped ? m_string_get_cstr(banner->banner) : NULL,
            NULL,
            0,
            NULL,
            NULL);
    }
    m_string_clear(banner->title);
    m_string_clear(banner->body);
    m_string_clear(banner->cover);
    m_string_clear(banner->banner);
    free(banner);
}

void gui_notify_with_banner(gui_t* gui, const char* title, const char* body, const char* cover) {
    gui_notify_banner_t* banner = malloc(sizeof(*banner));
    banner->gui = gui;
    m_string_init_set_cstr(banner->title, title);
    m_string_init_set_cstr(banner->body, body);
    m_string_init_set_cstr(banner->cover, cover);
    m_string_init(banner->banner);
    gui_notify_tmp_path("f95checker-banner.png", banner->banner);
    banner->cropped = false;
    jobs_submit(gui->app->jobs, gui_notify_banner_work, gui_notify_banner_done, banner);
}

void gui_notify_free(gui_t* gui) {
    for(size_t i = 0; i < ARRAY_LEN(gui->notify_sent); i++) {
        gui_notify_sent_free(gui->notify_sent[i]);
        gui->notify_sent[i] = NULL;
    }
    if(gui->notify == NULL) return;
    notify_free(gui->notify);
    gui->notify = NULL;
    m_string_clear(gui->notify_icon);
}
