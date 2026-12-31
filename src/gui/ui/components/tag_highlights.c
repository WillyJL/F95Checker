#include "../_ui.h"

static bool gui_ui_tag_highlights_content(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    ImGui_TextDisabled("Right click tags to cycle highlighting options");
    ImGui_SetNextItemWidth(-FLT_MIN);
    if(ImGui_IsWindowAppearing()) {
        ImGui_SetKeyboardFocusHere();
    }
    gui_ui_input_text(
        gui,
        "###tag_highlights_search",
        "Search tags...",
        gui->ui_state.tag_search,
        ImGuiInputTextFlags_None);
    if(ImGui_BeginPopupContextItemEx(
           "###tag_highlights_search_context",
           ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_text_context_ex(gui, gui->ui_state.tag_search, true, false);
        ImGui_EndPopup();
    }

    const ImVec2 display = gui->io->DisplaySize;
    ImGui_BeginChild(
        "###tag_highlights_list",
        (ImVec2){MIN(display.x * 0.5f, gui_ui_size(gui, 600.0f)), display.y * 0.5f},
        ImGuiChildFlags_None,
        ImGuiWindowFlags_None);
    gui_ui_tags_search(gui, m_string_get_cstr(gui->ui_state.tag_search), false, true);
    ImGui_EndChild();
    return false;
}

void gui_ui_tag_highlights_open(gui_t* gui) {
    m_string_reset(gui->ui_state.tag_search);
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "Tag highlight preferences",
            .id = "tag_highlights",
            .content = gui_ui_tag_highlights_content,
            .closable = true,
            .weak = true,
        });
}
