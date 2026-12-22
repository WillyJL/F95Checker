#include "../_ui.h"

typedef struct {
    gui_t* gui;
    tab_id_t id;
} gui_tab_close_t;

// By id, the tab could be closed some other way in the meantime
static void gui_ui_tab_close_now(void* ctx) {
    gui_tab_close_t* close = ctx;
    for each(tab_t*, tab, tab_list_t, close->gui->app->tabs) {
        if((*tab)->id == close->id) {
            app_tab_delete(close->gui->app, *tab);
            break;
        }
    }
    free(close);
}

static void gui_ui_tab_close_soon(gui_t* gui, void* ctx) {
    gui_tab_close_t* copy = malloc(sizeof(gui_tab_close_t));
    *copy = *(gui_tab_close_t*)ctx;
    copy->gui = gui;
    plat_run_soon(gui_ui_tab_close_now, copy);
}

// Closed once the frame is done, the tabs are being drawn
static void gui_ui_tab_close(gui_t* gui, tab_ptr tab) {
    gui_tab_close_t* close = malloc(sizeof(gui_tab_close_t));
    *close = (gui_tab_close_t){.gui = gui, .id = tab->id};
    if(!gui->app->settings->confirm_on_remove) {
        plat_run_soon(gui_ui_tab_close_now, close);
        return;
    }

    m_string_t name;
    m_string_init(name);
    m_string_t title;
    gui_ui_tab_name(gui, tab, name);
    m_string_init_printf(title, "Close tab %s", m_string_get_cstr(name));
    gui_ui_tab_name(gui, NULL, name);
    m_string_t message;
    m_string_init_printf(
        message,
        "Are you sure you want to close this tab?\nThe games will go back to %s tab.",
        m_string_get_cstr(name));
    const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Yes", .func = gui_ui_tab_close_soon, .ctx = close},
        {.text = mdi_cancel " No"},
    };
    gui_ui_msgbox_push(
        gui,
        msgbox_init(MSGBOX_LEVEL_WARN, m_string_get_cstr(title), m_string_get_cstr(message)),
        buttons,
        ARRAY_LEN(buttons),
        close,
        free);
    m_string_clear(message);
    m_string_clear(title);
    m_string_clear(name);
}

void gui_ui_tab_context_menu(gui_t* gui, tab_ptr tab) {
    ImGui_SetNextItemWidth(ImGui_GetContentRegionAvail().x);
    if(ImGui_IsWindowAppearing()) {
        ImGui_SetKeyboardFocusHere();
    }
    if(gui_ui_input_text(gui, "###tab_name", "Tab name", tab->name, ImGuiInputTextFlags_None)) {
        app_tab_changed(gui->app, tab, DB_TABS_COLUMN_name);
    }
    if(ImGui_BeginPopupContextItemEx("###tab_name_context", ImGuiPopupFlags_MouseButtonRight)) {
        if(gui_ui_text_context(gui, tab->name, true)) {
            app_tab_changed(gui->app, tab, DB_TABS_COLUMN_name);
        }
        ImGui_EndPopup();
    }

    char id[64];
    snprintf(id, sizeof(id), "%s###tab_icon_button", m_string_get_cstr(tab->icon));
    if(ImGui_Button(id)) {
        m_string_reset(gui->ui_state.icon_search);
        ImGui_OpenPopup("###tab_icon", ImGuiPopupFlags_None);
    }
    if(ImGui_BeginPopup("###tab_icon", ImGuiWindowFlags_None)) {
        const char* icon;
        if(gui_ui_icon_picker(gui, gui->ui_state.icon_search, &icon, false)) {
            m_string_set(tab->icon, icon);
            app_tab_changed(gui->app, tab, DB_TABS_COLUMN_icon);
            ImGui_CloseCurrentPopup();
        }
        ImGui_EndPopup();
    }
    ImGui_SameLine();
    if(ImGui_ButtonEx("Reset icon", (ImVec2){ImGui_GetContentRegionAvail().x, 0.0f})) {
        m_string_set(tab->icon, TAB_DEF_ICON);
        app_tab_changed(gui->app, tab, DB_TABS_COLUMN_icon);
    }

    // No color is stored with 0 alpha and shown as black, like Python
    float32_t color[3] = {tab->color.x, tab->color.y, tab->color.z};
    if(tab->color.w == 0.0f) {
        color[0] = color[1] = color[2] = 0.0f;
    }
    if(ImGui_ColorEdit3("###tab_color", color, ImGuiColorEditFlags_NoInputs)) {
        tab->color = (ImColor4){color[0], color[1], color[2], 1.0f};
        app_tab_changed(gui->app, tab, DB_TABS_COLUMN_color);
    }
    ImGui_SameLine();
    if(ImGui_ButtonEx("Reset color", (ImVec2){ImGui_GetContentRegionAvail().x, 0.0f})) {
        tab->color = (ImColor4){};
        app_tab_changed(gui->app, tab, DB_TABS_COLUMN_color);
    }

    if(ImGui_Button(mdi_trash_can_outline " Close (keeps games)")) {
        gui_ui_tab_close(gui, tab);
        ImGui_CloseCurrentPopup();
    }
}
