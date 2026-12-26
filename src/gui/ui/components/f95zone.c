#include "../_ui.h"

#include "gui/notify.h"

#define GUI_CAPTCHA_ID       "captcha"
#define GUI_NOTIFICATIONS_ID "notifications"

static void gui_ui_captcha_cancel(gui_t* gui, void* ctx) {
    app_f95zone_captcha_answer(gui->app, (uint32_t)(uintptr_t)ctx, false);
}

static void gui_ui_captcha_solve(gui_t* gui, void* ctx) {
    app_f95zone_captcha_answer(gui->app, (uint32_t)(uintptr_t)ctx, true);
}

// Like the prompt in Python's request()
static void gui_ui_captcha_open(gui_t* gui, uint32_t prompt) {
    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_WARN,
        "Cloudflare captcha",
        "F95Checker hit a Cloudflare captcha while connecting to F95zone.\n\n"
        "Click below to solve it in the integrated browser.\n"
        "(This prompt will expire after 2 minutes)");
    void* ctx = (void*)(uintptr_t)prompt;
    const gui_popup_button_t buttons[] = {
        {.text = mdi_cancel " Cancel", .func = gui_ui_captcha_cancel, .ctx = ctx},
        {.text = mdi_account_check_outline " Solve captcha",
         .func = gui_ui_captcha_solve,
         .ctx = ctx},
    };
    gui_ui_msgbox_push_id(gui, GUI_CAPTCHA_ID, msgbox, buttons, ARRAY_LEN(buttons), NULL, NULL);
}

typedef struct {
    int64_t alerts;
    int64_t inbox;
} gui_notifs_t;

static void gui_ui_notifs_open_pages(gui_t* gui, void* ctx) {
    const gui_notifs_t* notifs = ctx;
    m_string_t url;
    m_string_init(url);
    if(notifs->alerts > 0) {
        m_string_printf(url, "%s/account/alerts/", gui->app->f95zone_host);
        app_open_webpage(gui->app, m_string_get_cstr(url));
    }
    if(notifs->inbox > 0) {
        m_string_printf(url, "%s/direct-messages/", gui->app->f95zone_host);
        app_open_webpage(gui->app, m_string_get_cstr(url));
    }
    m_string_clear(url);
}

// Like the end of Python's check_notifs(), replacing the last one
static void gui_ui_notifs_open(gui_t* gui) {
    const app_refresh_t* refresh = &gui->app->refresh;
    gui_ui_popup_close(gui, GUI_NOTIFICATIONS_ID);
    m_string_t text;
    m_string_init(text);
    f95zone_notifs_message(refresh->notifs_alerts, refresh->notifs_inbox, text);
    if(m_string_empty_p(text)) {
        m_string_clear(text);
        return;
    }
    // Python's notification has an Open in Browser button, here clicking it shows the popup
    if(gui_notify_wanted(gui)) {
        gui_notify(gui, "Notifications", m_string_get_cstr(text), NULL, NULL);
    }
    m_string_cat_printf(
        text,
        "\n\nDo you want to view %s?",
        refresh->notifs_alerts + refresh->notifs_inbox > 1 ? "them" : "it");
    msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_INFO, "Notifications", m_string_get_cstr(text));
    m_string_clear(text);
    gui_notifs_t* notifs = malloc(sizeof(gui_notifs_t));
    *notifs = (gui_notifs_t){.alerts = refresh->notifs_alerts, .inbox = refresh->notifs_inbox};
    const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Yes", .func = gui_ui_notifs_open_pages, .ctx = notifs},
        {.text = mdi_cancel " No"},
    };
    gui_ui_msgbox_push_id(
        gui,
        GUI_NOTIFICATIONS_ID,
        msgbox,
        buttons,
        ARRAY_LEN(buttons),
        notifs,
        free);
}

void gui_ui_f95zone(gui_t* gui) {
    if(gui->ui_state.notifs_generation != gui->app->refresh.notifs_generation) {
        gui->ui_state.notifs_generation = gui->app->refresh.notifs_generation;
        gui_ui_notifs_open(gui);
    }

    const uint32_t prompt = app_f95zone_captcha_prompt(gui->app);
    if(prompt == gui->ui_state.captcha_prompt) return;
    gui->ui_state.captcha_prompt = prompt;
    // Expired or answered
    gui_ui_popup_close(gui, GUI_CAPTCHA_ID);
    if(prompt != 0) gui_ui_captcha_open(gui, prompt);
}
