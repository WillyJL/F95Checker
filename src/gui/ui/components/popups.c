#include "../_ui.h"

static void gui_ui_popup_free(gui_popup_t* popup) {
    if(popup->ctx_free != NULL) {
        popup->ctx_free(popup->ctx);
    }
    m_string_clear(popup->label);
    m_string_clear(popup->id);
    gui_popup_button_array_clear(popup->buttons);
    free(popup);
}

static gui_popup_t* gui_ui_popup_find(gui_t* gui, const char* id) {
    for each(gui_popup_t**, popup, gui_popup_ptr_list_t, gui->ui_state.popups) {
        if(!(*popup)->closed && m_string_equal_cstr_p((*popup)->id, id)) return *popup;
    }
    return NULL;
}

void gui_ui_popup_push(gui_t* gui, const gui_popup_params_t* params) {
    plat_assert(params->content);

    if(params->id != NULL) {
        gui_ui_popup_close(gui, params->id);
    }

    gui_popup_t* popup = malloc(sizeof(gui_popup_t));
    if(params->id != NULL) {
        m_string_init_set(popup->id, params->id);
    } else {
        // Numbers never collide with explicit ids, those are names
        m_string_init_printf(popup->id, "%" PRIu64, gui->ui_state.popups_next_id++);
    }
    m_string_init_printf(
        popup->label,
        "%s###popup_%s",
        params->title,
        m_string_get_cstr(popup->id));
    popup->content = params->content;
    popup->ctx = params->ctx;
    popup->ctx_free = params->ctx_free;
    popup->on_close = params->on_close;
    gui_popup_button_array_init(popup->buttons);
    for(size_t i = 0; i < params->buttons_count; i++) {
        gui_popup_button_array_push_back(popup->buttons, params->buttons[i]);
    }
    popup->footer = params->footer;
    popup->closable = params->closable;
    popup->weak = params->weak;
    popup->full_height = params->full_height;
    popup->width = params->width;
    popup->closed = false;
    gui_popup_ptr_list_push_back(gui->ui_state.popups, popup);
    PLAT_LOG_T(PFX, "Opened popup '%s'", m_string_get_cstr(popup->label));
}

void gui_ui_popup_close(gui_t* gui, const char* id) {
    gui_popup_t* popup = gui_ui_popup_find(gui, id);
    if(popup != NULL) {
        popup->closed = true;
    }
}

void gui_ui_popup_set_title(gui_t* gui, const char* id, const char* title) {
    gui_popup_t* popup = gui_ui_popup_find(gui, id);
    if(popup == NULL) return;
    m_string_printf(popup->label, "%s###popup_%s", title, m_string_get_cstr(popup->id));
}

bool gui_ui_popup_is_open(gui_t* gui, const char* id) {
    return gui_ui_popup_find(gui, id) != NULL;
}

static void gui_ui_popup_buttons(gui_t* gui, gui_popup_t* popup) {
    float32_t width = 0.0f;
    for each(const gui_popup_button_t*, button, gui_popup_button_array_t, popup->buttons) {
        width += ImGui_CalcTextSize(button->text).x + 2.0f * gui->style->FramePadding.x;
    }
    width += gui->style->ItemSpacing.x *
             (float32_t)(gui_popup_button_array_size(popup->buttons) - 1);
    if(popup->footer != NULL) {
        width += ImGui_CalcTextSize(popup->footer).x + gui->style->ItemSpacing.x;
    }

    // Align to the right
    const float32_t offset = ImGui_GetContentRegionAvail().x - width;
    if(offset > 0.0f) {
        ImGui_SetCursorPosX(ImGui_GetCursorPosX() + offset);
    }
    if(popup->footer != NULL) {
        ImGui_AlignTextToFramePadding();
        ImGui_TextUnformatted(popup->footer);
        ImGui_SameLine();
    }

    int32_t i = 0;
    for each(const gui_popup_button_t*, button, gui_popup_button_array_t, popup->buttons) {
        if(i > 0) {
            ImGui_SameLine();
        }
        ImGui_PushIDInt(i++);
        if(ImGui_Button(button->text)) {
            if(button->func != NULL) {
                button->func(gui, button->ctx);
            }
            popup->closed = true;
        }
        ImGui_PopID();
    }
}

// Returns true if ImGui_EndPopup() is needed
static bool gui_ui_popup_draw_inner(gui_t* gui, gui_popup_t* popup) {
    const char* label = m_string_get_cstr(popup->label);
    if(!ImGui_IsPopupOpen(label, ImGuiPopupFlags_None)) {
        ImGui_OpenPopup(label, ImGuiPopupFlags_None);
    }

    const ImVec2 size = gui->io->DisplaySize;
    const ImVec2 max = {size.x * 0.9f, size.y * 0.9f};
    const float32_t width = popup->width != NULL ? MIN(popup->width(gui), max.x) : 0.0f;
    ImGui_SetNextWindowSizeConstraints(
        (ImVec2){width, popup->full_height ? max.y : 0.0f},
        (ImVec2){popup->width != NULL ? width : max.x, max.y},
        NULL,
        NULL);
    ImGui_SetNextWindowPosEx(
        (ImVec2){size.x / 2.0f, size.y / 2.0f},
        ImGuiCond_Always,
        (ImVec2){0.5f, 0.5f});

    bool open = true;
    if(!ImGui_BeginPopupModal(
           label,
           popup->closable ? &open : NULL,
           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        popup->closed = true;
        return false;
    }

    ImGui_BeginGroup();
    gui->ui_state.popup_keep_weak = false;
    if(popup->content(gui, popup->ctx)) {
        popup->closed = true;
    }
    ImGui_EndGroup();
    ImGui_Spacing();

    if(!gui_popup_button_array_empty_p(popup->buttons)) {
        gui_ui_popup_buttons(gui, popup);
    }

    if(popup->weak && !gui->ui_state.popup_keep_weak && gui_ui_should_close_weak_modal(gui)) {
        popup->closed = true;
    }
    if(popup->closed) {
        ImGui_CloseCurrentPopup();
    }
    return true;
}

static bool gui_ui_popup_draw(gui_t* gui, gui_popup_t* popup) {
    const bool begun = gui_ui_popup_draw_inner(gui, popup);
    if(popup->closed && popup->on_close != NULL) {
        popup->on_close(gui, popup->ctx);
    }
    return begun;
}

void gui_ui_popups_init(gui_t* gui) {
    gui_popup_ptr_list_init(gui->ui_state.popups);
    gui->ui_state.popups_next_id = 0;
}

void gui_ui_popups(gui_t* gui) {
    // Callbacks can push more popups, leave those for the next frame
    size_t remaining = gui_popup_ptr_list_size(gui->ui_state.popups);
    size_t begun = 0;
    for each(gui_popup_t**, popup, gui_popup_ptr_list_t, gui->ui_state.popups) {
        if(remaining-- == 0) break;
        if((*popup)->closed) continue;
        if(gui_ui_popup_draw(gui, *popup)) {
            begun++;
        }
    }
    // Each popup is inside the previous one, this gives them the proper stacking order
    for(size_t i = 0; i < begun; i++) {
        ImGui_EndPopup();
    }

    for each(gui_popup_t**, popup, gui_popup_ptr_list_t, gui->ui_state.popups) {
        if(!(*popup)->closed) continue;
        PLAT_LOG_T(PFX, "Closed popup '%s'", m_string_get_cstr((*popup)->label));
        gui_ui_popup_free(*popup);
        gui_popup_ptr_list_remove(gui->ui_state.popups, popup_it);
    }
}

void gui_ui_popups_free(gui_t* gui) {
    for each(gui_popup_t**, popup, gui_popup_ptr_list_t, gui->ui_state.popups) {
        gui_ui_popup_free(*popup);
    }
    gui_popup_ptr_list_clear(gui->ui_state.popups);
}
