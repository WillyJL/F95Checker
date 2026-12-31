#include "../_ui.h"

void gui_ui_framed_text_begin(gui_t* gui, ImColor4 color, bool interaction) {
    if(interaction) {
        ImGui_PushStyleColor4(ImGuiCol_ButtonActive, color);
        ImGui_PushStyleColor4(ImGuiCol_ButtonHovered, color);
    } else {
        ImGui_PushItemFlag(ImGuiItemFlags_Disabled, true);
    }
    ImGui_PushStyleColor4(ImGuiCol_Button, color);
    ImGui_PushStyleColor4(ImGuiCol_Text, gui_ui_color_text(gui, color));
    ImGui_PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
}

void gui_ui_framed_text_end(gui_t* gui, bool interaction) {
    UNUSED(gui);

    ImGui_PopStyleVar();
    if(interaction) {
        ImGui_PopStyleColorEx(4);
    } else {
        ImGui_PopStyleColorEx(2);
        ImGui_PopItemFlag();
    }
}
