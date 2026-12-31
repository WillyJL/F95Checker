#include "../_ui.h"

#include <dcimgui/dcimgui_internal.h>

GUI_IMGUI_CALLBACK static int32_t gui_ui_input_text_resize_callback(
    ImGuiInputTextCallbackData* data) {
    if(data->EventFlag & ImGuiInputTextFlags_CallbackResize) {
        m_string_ptr str = data->UserData;
        m_str1ng_set_size(str, strlen(data->Buf));
        m_string_reserve(str, data->BufTextLen + 1);
        m_str1ng_set_size(str, data->BufTextLen);
        data->Buf = (char*)m_string_get_cstr(str);
    }

    return 0;
}

bool gui_ui_input_text(
    gui_t* gui,
    const char* label,
    const char* hint,
    m_string_ptr str,
    ImGuiInputTextFlags flags) {
    return gui_ui_input_text_ex(gui, label, hint, str, flags, false);
}

// Over the right end of the input, which stays the last item as if the text was edited by typing
static bool gui_ui_input_text_clear_button(gui_t* gui, m_string_ptr str) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    const ImGuiLastItemData input = ctx->LastItemData;
    const float32_t size = input.Rect.Max.y - input.Rect.Min.y;
    const ImRect bb = {
        .Min = {input.Rect.Max.x - size, input.Rect.Min.y},
        .Max = input.Rect.Max,
    };
    const ImGuiID id = ImGui_GetIDWithSeedStr("clear", NULL, input.ID);
    bool pressed = false;
    if(ImGui_ItemAdd(bb, id)) {
        bool hovered;
        bool held;
        pressed = ImGui_ButtonBehavior(bb, id, &hovered, &held, ImGuiButtonFlags_None);
        ImDrawList* draw_list = ImGui_GetWindowDrawList();
        if(hovered || held) {
            ImDrawList_AddRectFilledEx(
                draw_list,
                bb.Min,
                bb.Max,
                ImGui_GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered),
                gui->style->FrameRounding,
                ImDrawFlags_None);
        }
        const ImVec2 icon_size = ImGui_CalcTextSize(mdi_close);
        ImDrawList_AddText(
            draw_list,
            (ImVec2){
                bb.Min.x + (size - icon_size.x) / 2,
                bb.Min.y + (size - icon_size.y) / 2,
            },
            ImGui_GetColorU32(hovered ? ImGuiCol_Text : ImGuiCol_TextDisabled),
            mdi_close);
    }
    ctx->LastItemData = input;
    if(pressed) {
        m_string_reset(str);
        ctx->LastItemData.StatusFlags |= ImGuiItemStatusFlags_Edited;
    }
    return pressed;
}

bool gui_ui_input_text_ex(
    gui_t* gui,
    const char* label,
    const char* hint,
    m_string_ptr str,
    ImGuiInputTextFlags flags,
    bool clear_button) {
    clear_button = clear_button && !m_string_empty_p(str);
    if(clear_button) {
        ImGui_SetNextItemAllowOverlap();
    }
    // FIXME: add right click actions and icon support
    bool changed = ImGui_InputTextWithHintEx(
        label,
        hint,
        (char*)m_string_get_cstr(str),
        m_string_capacity(str),
        flags | ImGuiInputTextFlags_CallbackResize,
        gui_ui_input_text_resize_callback,
        str);
    if(clear_button && gui_ui_input_text_clear_button(gui, str)) {
        changed = changed || !(flags & ImGuiInputTextFlags_EnterReturnsTrue);
    }
    return changed;
}

bool gui_ui_input_text_multiline(
    gui_t* gui,
    const char* label,
    m_string_ptr str,
    ImVec2 size,
    ImGuiInputTextFlags flags) {
    UNUSED(gui);

    // Its frame and child window use the same id, which Dear ImGui reports as a conflict when
    // checking all items in debug builds
    ImGui_PushItemFlag(ImGuiItemFlags_AllowDuplicateId, true);
    const bool changed = ImGui_InputTextMultilineEx(
        label,
        (char*)m_string_get_cstr(str),
        m_string_capacity(str),
        size,
        flags | ImGuiInputTextFlags_CallbackResize,
        gui_ui_input_text_resize_callback,
        str);
    ImGui_PopItemFlag();
    return changed;
}

bool gui_ui_text_context(gui_t* gui, m_string_ptr str, bool editable) {
    return gui_ui_text_context_ex(gui, str, editable, true);
}

bool gui_ui_text_context_ex(gui_t* gui, m_string_ptr str, bool editable, bool icons) {
    bool changed = false;
    if(ImGui_Selectable(mdi_content_copy " Copy")) {
        ImGui_SetClipboardText(m_string_get_cstr(str));
    }
    if(!editable) return false;
    if(ImGui_Selectable(mdi_content_paste " Paste")) {
        const char* clipboard = ImGui_GetClipboardText();
        if(clipboard != NULL) {
            m_string_cat_cstr(str, clipboard);
            changed = true;
        }
    }
    if(ImGui_Selectable(mdi_trash_can_outline " Clear")) {
        m_string_reset(str);
        changed = true;
    }
    // Python opened a separate popup, a submenu changes the text right away so it can be saved
    if(icons) {
        if(ImGui_IsWindowAppearing()) {
            m_string_reset(gui->ui_state.icon_search);
        }
        if(ImGui_BeginMenu(mdi_tooltip_image_outline " Icons")) {
            const char* icon;
            if(gui_ui_icon_picker(gui, gui->ui_state.icon_search, &icon, true)) {
                m_string_cat_cstr(str, icon);
                changed = true;
            }
            ImGui_EndMenu();
        }
    }
    return changed;
}
