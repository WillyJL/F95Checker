#include "../_ui.h"

bool gui_ui_icon_picker_match(const mdi_name_t* entry, const char* search) {
    if(search[0] == '\0' || strcmp(entry->icon, search) == 0) return true;
    for(const char* start = entry->name; *start != '\0'; start++) {
        size_t i = 0;
        while(search[i] != '\0' && tolower((unsigned char)search[i]) == start[i]) {
            i++;
        }
        if(search[i] == '\0') return true;
    }
    return false;
}

bool gui_ui_icon_picker(gui_t* gui, m_string_ptr search, const char** picked, bool keep_open) {
    ImGui_SetNextItemWidth(-FLT_MIN);
    if(ImGui_IsWindowAppearing()) {
        ImGui_SetKeyboardFocusHere();
    }
    gui_ui_input_text(gui, "###icon_search", "Search icons...", search, ImGuiInputTextFlags_None);
    if(ImGui_BeginPopupContextItemEx("###icon_search_context", ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_text_context_ex(gui, search, true, false);
        ImGui_EndPopup();
    }

    // Only the visible ones are drawn, out of thousands
    static uint16_t shown[UINT16_MAX];
    int32_t shown_count = 0;
    const char* query = m_string_get_cstr(search);
    for(size_t i = 0; i < mdi_names_count && i < ARRAY_LEN(shown); i++) {
        if(gui_ui_icon_picker_match(&mdi_names[i], query)) {
            shown[shown_count++] = (uint16_t)i;
        }
    }

    bool clicked = false;
    ImGui_BeginChild(
        "###icon_list",
        (ImVec2){gui_ui_size(gui, 250.0f), gui->io->DisplaySize.y * 0.35f},
        ImGuiChildFlags_None,
        ImGuiWindowFlags_None);
    ImGuiListClipper clipper = {0};
    ImGuiListClipper_Begin(&clipper, shown_count, -1.0f);
    while(ImGuiListClipper_Step(&clipper)) {
        for(int32_t i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
            const mdi_name_t* entry = &mdi_names[shown[i]];
            char label[128];
            snprintf(label, sizeof(label), "%s  %s###icon_%d", entry->icon, entry->name, shown[i]);
            if(ImGui_SelectableEx(
                   label,
                   false,
                   keep_open ? ImGuiSelectableFlags_NoAutoClosePopups : ImGuiSelectableFlags_None,
                   (ImVec2){})) {
                *picked = entry->icon;
                clicked = true;
            }
        }
    }
    ImGui_EndChild();
    return clicked;
}
