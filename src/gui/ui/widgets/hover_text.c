#include "../_ui.h"

void gui_ui_hover_text(gui_t* gui, const char* hover_text, const char* text, bool force) {
    if(text != NULL) {
        ImGui_TextDisabled("%s", text);
    }
    if(force || ImGui_IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui_BeginTooltip();
        ImGui_PushTextWrapPos(MIN(ImGui_GetFontSize() * 35.0f, gui->io->DisplaySize.x));
        ImGui_TextUnformatted(hover_text);
        ImGui_PopTextWrapPos();
        ImGui_EndTooltip();
    }
}
