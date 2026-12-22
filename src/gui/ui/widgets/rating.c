#include "../_ui.h"

#include <dcimgui/dcimgui_internal.h>

#define GUI_UI_RATING_STARS 5

bool gui_ui_rating(gui_t* gui, const char* id, float32_t* value) {
    ImColor4 accent = gui->style->Colors[ImGuiCol_ButtonHovered];
    const float32_t star_width = ImGui_CalcTextSize(mdi_star).x;
    const ImVec2 pos = ImGui_GetCursorPos();
    // Stars are lowered to the line's text baseline, like in table rows aligned to frame padding
    const float32_t baseline = ImGui_GetCurrentWindowRead()->DC.CurrLineTextBaseOffset;
    ImGui_InvisibleButton(
        id,
        (ImVec2){star_width * GUI_UI_RATING_STARS, baseline + ImGui_GetTextLineHeight()},
        ImGuiButtonFlags_None);
    const bool active = ImGui_IsItemActive();
    const bool hovered = ImGui_IsItemHovered(ImGuiHoveredFlags_None);
    const bool done = ImGui_IsItemDeactivated();

    // Left half of a star is a half star, right half a full one
    float32_t show = *value;
    if(active || hovered) {
        const float32_t x = ImGui_GetMousePos().x - ImGui_GetItemRectMin().x;
        show = CLAMP((floorf(x * 2 / star_width) + 1) / 2, 0.0f, (float32_t)GUI_UI_RATING_STARS);
        if(active) {
            if(ImGui_IsItemClicked()) {
                // Clicking the current rating resets it
                *value = show == *value ? 0.0f : show;
            } else if(ImGui_IsMouseDragging(ImGuiMouseButton_Left, -1.0f)) {
                *value = show;
            }
        } else {
            accent.w *= 0.69f;
        }
    }

    // SameLine() brings back the baseline, setting the position alone would start a new line
    ImGui_SameLineEx(0.0f, 0.0f);
    ImGui_SetCursorPosX(pos.x);
    for(int32_t i = 1; i <= GUI_UI_RATING_STARS; i++) {
        const bool filled = show > i - 1;
        const char* icon = show >= i ? mdi_star : mdi_star_outline;
        if(filled && show < i) {
            const ImVec2 star_pos = ImGui_GetCursorPos();
            ImGui_TextUnformatted(mdi_star_outline);
            ImGui_SameLineEx(0.0f, 0.0f);
            ImGui_SetCursorPos(star_pos);
            icon = mdi_star_half;
        }
        if(filled) {
            ImGui_TextColored(accent, "%s", icon);
        } else {
            ImGui_TextUnformatted(icon);
        }
        ImGui_SameLineEx(0.0f, 0.0f);
    }
    ImGui_Dummy((ImVec2){0.0f, 0.0f});

    return done;
}
