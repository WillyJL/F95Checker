#include "../_ui.h"

void gui_ui_label(gui_t* gui, label_ptr label, bool short_name) {
    const bool quick_filter = gui->app->settings->quick_filters;
    m_string_t text;
    m_string_init(text);
    if(short_name) {
        label_short_name(label, text);
    } else {
        m_string_set(text, label->name);
    }
    m_string_cat_printf(text, "###label_%d", label->id);

    gui_ui_framed_text_begin(gui, label->color, quick_filter);
    if(ImGui_SmallButton(m_string_get_cstr(text)) && quick_filter) {
        // TODO: add label filter
    }
    if(short_name && ImGui_IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui_BeginTooltip();
        ImGui_PushFontFloat(gui->fonts.base, gui->fonts.base->LegacySize);
        gui_ui_label(gui, label, false);
        ImGui_PopFont();
        ImGui_EndTooltip();
    }
    gui_ui_framed_text_end(gui, quick_filter);
    m_string_clear(text);
}

void gui_ui_game_labels(gui_t* gui, game_t* game, bool wrap, bool small, bool short_name) {
    float32_t small_y = 0.0f;
    if(small) {
        // Centered on the line of normal text it's next to
        short_name = true;
        const float32_t line_height = ImGui_GetTextLineHeight();
        ImGui_PushFontFloat(gui->fonts.base, 14.0f);
        ImGui_BeginGroup();
        small_y = ImGui_GetCursorPosY() + (line_height - ImGui_GetTextLineHeight()) / 2.0f;
    }
    const float32_t pad = 2.0f * gui->style->FramePadding.x + gui->style->ItemSpacing.x;
    m_string_t text;
    m_string_init(text);
    bool first = true;
    for each(label_ptr*, label, label_ptr_list_t, game->labels) {
        if(!first) {
            ImGui_SameLine();
        }
        first = false;
        if(wrap) {
            if(short_name) {
                label_short_name(*label, text);
            } else {
                m_string_set(text, (*label)->name);
            }
            if(ImGui_GetContentRegionAvail().x <
               ImGui_CalcTextSize(m_string_get_cstr(text)).x + pad) {
                ImGui_NewLine();
            }
        }
        // SameLine() goes back to where the line started
        if(small) {
            ImGui_SetCursorPosY(small_y);
        }
        gui_ui_label(gui, *label, short_name);
    }
    m_string_clear(text);
    if(small) {
        ImGui_EndGroup();
        ImGui_PopFont();
    }
}
