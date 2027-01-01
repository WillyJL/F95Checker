#include "../_ui.h"

#include "gui/notify.h"

typedef struct {
    msgbox_t* msgbox;
    void* ctx;
    void (*ctx_free)(void* ctx);
} gui_msgbox_t;

static const struct {
    const char* icon;
    ImVec4 color;
} gui_ui_msgbox_level[_MSGBOX_LEVEL_MAX] = {
    [MSGBOX_LEVEL_INFO] = {mdi_information, {0.10f, 0.69f, 0.95f, 1.0f}},
    [MSGBOX_LEVEL_WARN] = {mdi_alert_rhombus, {0.95f, 0.69f, 0.10f, 1.0f}},
    [MSGBOX_LEVEL_ERROR] = {mdi_alert_octagon, {0.95f, 0.22f, 0.22f, 1.0f}},
};

static void gui_ui_msgbox_more(
    gui_t* gui,
    m_string_ptr more,
    float32_t icon_width,
    float32_t message_height) {
    ImGui_NewLine();
    if(!ImGui_TreeNodeEx("More info", ImGuiTreeNodeFlags_SpanAvailWidth)) {
        // ImGui_EndGroup() includes the whole last item, and this one spans the available width, so
        // the popup would get wider every frame
        ImGui_SameLineEx(0.0f, 0.0f);
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
        return;
    }

    const char* text = m_string_get_cstr(more);
    ImGui_PushFontFloat(gui->fonts.mono, 15.0f);
    const ImVec2 text_size = ImGui_CalcTextSize(text);
    const float32_t padding = gui_ui_size(gui, 26.0f) + gui->style->ScrollbarSize;
    const ImVec2 size = {
        MIN(text_size.x + padding, gui->io->DisplaySize.x * 0.8f - icon_width),
        MIN(text_size.y + padding, gui->io->DisplaySize.y * 0.7f - message_height),
    };
    // Same as gui_ui_input_text_multiline(), its parts share an id
    ImGui_PushItemFlag(ImGuiItemFlags_AllowDuplicateId, true);
    ImGui_InputTextMultilineEx(
        "###more_info",
        (char*)text,
        m_string_size(more) + 1,
        size,
        ImGuiInputTextFlags_ReadOnly,
        NULL,
        NULL);
    ImGui_PopItemFlag();
    if(ImGui_BeginPopupContextItem()) {
        if(ImGui_Selectable(mdi_content_copy " Copy")) {
            ImGui_SetClipboardText(text);
        }
        ImGui_EndPopup();
    }
    ImGui_PopFont();
    ImGui_TreePop();
}

static bool gui_ui_msgbox_content(gui_t* gui, void* ctx) {
    gui_msgbox_t* state = ctx;
    msgbox_t* msgbox = state->msgbox;
    const bool has_more = !m_string_empty_p(msgbox->more);
    const float32_t spacing = 2.0f * gui->style->ItemSpacing.x;

    const char* icon = gui_ui_msgbox_level[msgbox->level].icon;
    ImGui_PushFontFloat(gui->fonts.base, 69.0f);
    const ImVec2 icon_size = ImGui_CalcTextSize(icon);
    ImGui_TextColored(gui_ui_msgbox_level[msgbox->level].color, "%s", icon);
    ImGui_PopFont();
    ImGui_SameLineEx(0.0f, spacing);

    ImGui_BeginGroup();
    const char* message = m_string_get_cstr(msgbox->message);
    float32_t message_height = ImGui_CalcTextSize(message).y;
    if(has_more) {
        message_height += ImGui_GetTextLineHeightWithSpacing() + ImGui_GetFrameHeightWithSpacing();
    }
    // Center short messages next to the icon
    if(icon_size.y > message_height) {
        ImGui_Dummy(
            (ImVec2){0.0f, (icon_size.y - message_height) / 2.0f - gui->style->ItemSpacing.y});
    }
    ImGui_TextUnformatted(message);
    if(has_more) {
        gui_ui_msgbox_more(gui, msgbox->more, icon_size.x, message_height);
    }
    ImGui_EndGroup();
    ImGui_SameLineEx(0.0f, spacing);
    ImGui_Dummy((ImVec2){0.0f, 0.0f});
    return false;
}

static void gui_ui_msgbox_free(void* ctx) {
    gui_msgbox_t* state = ctx;
    if(state->ctx_free != NULL) {
        state->ctx_free(state->ctx);
    }
    msgbox_free(state->msgbox);
    free(state);
}

void gui_ui_msgbox_push_id(
    gui_t* gui,
    const char* id,
    msgbox_t* msgbox,
    const gui_popup_button_t* buttons,
    size_t buttons_count,
    void* ctx,
    void (*ctx_free)(void* ctx)) {
    static const gui_popup_button_t ok = {.text = mdi_check " Ok"};

    if(gui_notify_wanted(gui)) {
        switch(
            gui_notify_msgbox_action(
                msgbox->level,
                m_string_get_cstr(msgbox->title),
                gui_notify_hidden(gui),
                false)) {
        case GUI_NOTIFY_MSGBOX_SHOW:
            break;
        case GUI_NOTIFY_MSGBOX_NOTIFY:
            // Python uses its error.png, which isn't embedded
            gui_notify(
                gui,
                "Oops",
                "Something went wrong! Click to view the error.",
                "dialog-error",
                NULL,
                NULL,
                0,
                NULL,
                NULL);
            break;
        case GUI_NOTIFY_MSGBOX_DROP:
            PLAT_LOG_D(PFX, "Dropped '%s' while hidden", m_string_get_cstr(msgbox->title));
            msgbox_free(msgbox);
            if(ctx_free != NULL) ctx_free(ctx);
            return;
        }
    }

    gui_msgbox_t* state = malloc(sizeof(gui_msgbox_t));
    state->msgbox = msgbox;
    state->ctx = ctx;
    state->ctx_free = ctx_free;

    // Has to be acknowledged with a button, so it isn't closable or weak
    const gui_popup_params_t params = {
        .title = m_string_get_cstr(msgbox->title),
        .id = id,
        .content = gui_ui_msgbox_content,
        .ctx = state,
        .ctx_free = gui_ui_msgbox_free,
        .buttons = buttons_count > 0 ? buttons : &ok,
        .buttons_count = buttons_count > 0 ? buttons_count : 1,
    };
    gui_ui_popup_push(gui, &params);
}

void gui_ui_msgbox_push(
    gui_t* gui,
    msgbox_t* msgbox,
    const gui_popup_button_t* buttons,
    size_t buttons_count,
    void* ctx,
    void (*ctx_free)(void* ctx)) {
    gui_ui_msgbox_push_id(gui, NULL, msgbox, buttons, buttons_count, ctx, ctx_free);
}
