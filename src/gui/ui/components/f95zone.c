#include "../_ui.h"

#define GUI_CAPTCHA_ID "captcha"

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

void gui_ui_f95zone(gui_t* gui) {
    const uint32_t prompt = app_f95zone_captcha_prompt(gui->app);
    if(prompt == gui->ui_state.captcha_prompt) return;
    gui->ui_state.captcha_prompt = prompt;
    // Expired or answered
    gui_ui_popup_close(gui, GUI_CAPTCHA_ID);
    if(prompt != 0) gui_ui_captcha_open(gui, prompt);
}
