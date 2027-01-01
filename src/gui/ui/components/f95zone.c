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
    const gui_notifs_t counts = {.alerts = refresh->notifs_alerts, .inbox = refresh->notifs_inbox};
    if(gui_notify_wanted(gui)) {
        gui_notifs_t* notify_notifs = malloc(sizeof(gui_notifs_t));
        *notify_notifs = counts;
        const gui_popup_button_t notify_buttons[] = {
            {.text = "Open in Browser", .func = gui_ui_notifs_open_pages, .ctx = notify_notifs},
        };
        gui_notify(
            gui,
            "Notifications",
            m_string_get_cstr(text),
            NULL,
            NULL,
            notify_buttons,
            ARRAY_LEN(notify_buttons),
            notify_notifs,
            free);
    }
    m_string_cat_printf(
        text,
        "\n\nDo you want to view %s?",
        refresh->notifs_alerts + refresh->notifs_inbox > 1 ? "them" : "it");
    msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_INFO, "Notifications", m_string_get_cstr(text));
    m_string_clear(text);
    gui_notifs_t* notifs = malloc(sizeof(gui_notifs_t));
    *notifs = counts;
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

static const char* const gui_search_categories[] = {
    [APP_SEARCH_GAMES] = "Games",
    [APP_SEARCH_COMICS] = "Comics",
    [APP_SEARCH_ANIMATIONS] = "Animations",
    [APP_SEARCH_ASSETS] = "Assets",
};
static_assert(ARRAY_LEN(gui_search_categories) == _APP_SEARCH_CATEGORY_MAX);

static const char* const gui_search_searches[] = {"Title", "Creator"};

typedef struct {
    m_string_t query;
    int32_t category;
    int32_t search;
    // Of the last search, the query as typed
    m_string_t ran_query;
    int32_t ran_category;
    int32_t ran_search;
} gui_search_t;

static void gui_ui_search_free(void* ctx) {
    gui_search_t* search = ctx;
    m_string_clear(search->query);
    m_string_clear(search->ran_query);
    free(search);
}

static void gui_ui_search_run(gui_t* gui, gui_search_t* search, bool do_login) {
    m_string_set(search->ran_query, search->query);
    search->ran_category = search->category;
    search->ran_search = search->search;
    app_search(
        gui->app,
        (app_search_category_t)search->category,
        search->search == 1,
        m_string_get_cstr(search->query),
        do_login);
}

static void gui_ui_search_lowercase(const char* text, char* out, size_t size) {
    size_t i = 0;
    for(; text[i] != '\0' && i < size - 1; i++) {
        out[i] = (char)tolower((uint8_t)text[i]);
    }
    out[i] = '\0';
}

static void gui_ui_search_result(gui_t* gui, const f95zone_search_result_t* result) {
    const bool added = game_ptr_dict_get(gui->app->games, (*result)->id) != NULL;
    ImGui_PushIDInt((*result)->id);
    ImGui_BeginDisabled(added);
    m_string_t text;
    m_string_init_set(text, (*result)->title);
    if(!m_string_empty_p((*result)->creator)) {
        m_string_cat_printf(text, " [%s]", m_string_get_cstr((*result)->creator));
    }
    const bool clicked = ImGui_SelectableEx(
        m_string_get_cstr(text),
        false,
        ImGuiSelectableFlags_NoAutoClosePopups,
        (ImVec2){0.0f, 0.0f});
    m_string_clear(text);
    ImGui_EndDisabled();
    ImGui_PopID();
    if(clicked) {
        f95zone_thread_match_array_t threads;
        f95zone_thread_match_array_init(threads);
        f95zone_thread_match_t* thread = f95zone_thread_match_array_push_new(threads);
        m_string_set((*thread)->title, (*result)->title);
        (*thread)->id = (*result)->id;
        gui_ui_games_add(gui, threads, false, false);
        f95zone_thread_match_array_clear(threads);
    }
}

// Like Python's open_search_popup()
static bool gui_ui_search_content(gui_t* gui, void* ctx) {
    gui_search_t* search = ctx;
    ImGui_SetNextItemWidth(gui_ui_size(gui, 115.0f));
    if(ImGui_ComboChar(
           "###category",
           &search->category,
           gui_search_categories,
           ARRAY_LEN(gui_search_categories))) {
        gui_ui_search_run(gui, search, true);
    }
    ImGui_SameLine();
    ImGui_SetNextItemWidth(gui_ui_size(gui, 85.0f));
    if(ImGui_ComboChar(
           "###search",
           &search->search,
           gui_search_searches,
           ARRAY_LEN(gui_search_searches))) {
        gui_ui_search_run(gui, search, true);
    }
    ImGui_SameLine();
    const char* button = mdi_magnify " Search";
    ImGui_SetNextItemWidth(
        -(ImGui_CalcTextSize(button).x + 2.0f * gui->style->FramePadding.x) -
        gui->style->ItemSpacing.x);
    const bool entered = gui_ui_input_text(
        gui,
        "###query",
        "Search threads...",
        search->query,
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui_SameLine();
    if(ImGui_Button(button) || entered) {
        gui_ui_search_run(gui, search, true);
    }

    app_t* app = gui->app;
    const char* real_query = app_search_query(app);
    if(strcmp(real_query, m_string_get_cstr(search->ran_query)) != 0) {
        ImGui_TextDisabled(
            "Note: the real search query is different because Latest Updates struggles "
            "searching some words/symbols");
    }
    char search_name[16];
    char category_name[16];
    gui_ui_search_lowercase(
        gui_search_searches[search->ran_search],
        search_name,
        sizeof(search_name));
    gui_ui_search_lowercase(
        gui_search_categories[search->ran_category],
        category_name,
        sizeof(category_name));
    const app_search_state_t state = app_search_state(app);
    const f95zone_search_result_array_t* results = app_search_results(app);
    if(state != APP_SEARCH_DONE || f95zone_search_result_array_empty_p(*results)) {
        ImGui_Text(
            "Running F95zone search for %s '%s' in %s category...",
            search_name,
            real_query,
            category_name);
        ImGui_TextUnformatted("Status:");
        ImGui_SameLine();
        switch(state) {
        case APP_SEARCH_NONE:
        case APP_SEARCH_RUNNING:
            ImGui_TextUnformatted("Searching...");
            break;
        case APP_SEARCH_DONE:
            ImGui_TextUnformatted("No results!");
            break;
        case APP_SEARCH_LOGIN:
            ImGui_TextUnformatted("Login to F95zone necessary, click Search to continue");
            break;
        case APP_SEARCH_FAILED:
            ImGui_TextUnformatted("Search failed!");
            break;
        }
        return false;
    }
    ImGui_TextUnformatted("Click on any of the results to add it, click Ok when you're finished.");
    ImGui_Text(
        "Latest Updates search results for %s '%s' in %s category:",
        search_name,
        real_query,
        category_name);
    ImGui_TextUnformatted("\n");
    for each(const f95zone_search_result_t*, result, f95zone_search_result_array_t, *results) {
        gui_ui_search_result(gui, result);
    }
    // ImGui_EndGroup() includes the whole last item, and results span the available width, so the
    // popup would get wider every frame
    ImGui_SameLineEx(0.0f, 0.0f);
    ImGui_Dummy((ImVec2){0.0f, 0.0f});
    return false;
}

void gui_ui_search_open(gui_t* gui, const char* query) {
    static const gui_popup_button_t ok = {.text = mdi_check " Ok"};
    gui_search_t* search = malloc(sizeof(gui_search_t));
    *search = (gui_search_t){};
    m_string_init_set_cstr(search->query, query);
    m_string_init(search->ran_query);
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "F95zone thread search",
            .id = "search",
            .content = gui_ui_search_content,
            .ctx = search,
            .ctx_free = gui_ui_search_free,
            .buttons = &ok,
            .buttons_count = 1,
            .closable = true,
            .weak = true,
        });
    // Like Python, the first search doesn't ask to log in
    gui_ui_search_run(gui, search, false);
}
