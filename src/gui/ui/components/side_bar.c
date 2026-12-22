#include "_side_bar.h"

#include "../ui.h"
#include "gui/window.h"

float32_t gui_ui_side_bar_right_width(gui_t* gui) {
    return gui_ui_size(gui, 90.0f);
}

static float32_t gui_ui_side_bar_checkbox_offset(gui_t* gui) {
    return gui_ui_side_bar_right_width(gui) - ImGui_GetFrameHeight();
}

bool gui_ui_side_bar_section(gui_t* gui, const char* name, bool collapsible) {
    if(collapsible && !ImGui_CollapsingHeader(name, ImGuiTreeNodeFlags_None)) {
        return false;
    }
    char id[64];
    snprintf(id, sizeof(id), "###settings_%s", name);
    if(!ImGui_BeginTable(id, 2, ImGuiTableFlags_NoClip)) {
        return false;
    }
    const float32_t right_width = gui_ui_side_bar_right_width(gui);
    ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
    ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui_TableNextRow();
    ImGui_TableSetColumnIndex(1);
    ImGui_Dummy((ImVec2){right_width, 1.0f});
    ImGui_PushItemWidth(right_width);
    return true;
}

void gui_ui_side_bar_section_end(gui_t* gui) {
    UNUSED(gui);
    ImGui_PopItemWidth();
    ImGui_EndTable();
    ImGui_Spacing();
}

void gui_ui_side_bar_label(gui_t* gui, const char* label, const char* tooltip) {
    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_TextUnformatted(label);
    if(tooltip != NULL) {
        ImGui_SameLine();
        gui_ui_hover_text(gui, tooltip, "(?)", false);
    }
    ImGui_TableNextColumn();
}

void gui_ui_side_bar_info(gui_t* gui, const char* text) {
    gui_ui_side_bar_label(gui, text, NULL);
    ImGui_TextUnformatted("");
    ImGui_Spacing();
}

bool gui_ui_side_bar_checkbox(gui_t* gui, const char* id, bool* value, db_settings_column_t column) {
    ImGui_SetCursorPosX(ImGui_GetCursorPosX() + gui_ui_side_bar_checkbox_offset(gui));
    const bool changed = gui_ui_checkbox(gui, id, value);
    if(changed) {
        app_setting_changed(gui->app, column);
    }
    return changed;
}

bool gui_ui_side_bar_color(
    gui_t* gui,
    const char* id,
    ImColor4* value,
    db_settings_column_t column) {
    ImGui_SetCursorPosX(ImGui_GetCursorPosX() + gui_ui_side_bar_checkbox_offset(gui));
    const bool changed = ImGui_ColorEdit3(id, &value->x, ImGuiColorEditFlags_NoInputs);
    if(changed) {
        value->w = 1.0f;
        gui_ui_apply_styles(gui);
        app_setting_changed(gui->app, column);
    }
    return changed;
}

bool gui_ui_side_bar_drag_int(
    gui_t* gui,
    const char* id,
    int32_t* value,
    db_settings_column_t column,
    float32_t speed,
    int32_t min,
    int32_t max,
    const char* format) {
    const bool changed = ImGui_DragIntEx(
        id,
        value,
        speed,
        min,
        max,
        format != NULL ? format : "%d",
        ImGuiSliderFlags_AlwaysClamp);
    if(changed) {
        app_setting_changed(gui->app, column);
    }
    return changed;
}

bool gui_ui_side_bar_drag_float(
    gui_t* gui,
    const char* id,
    float32_t* value,
    db_settings_column_t column,
    float32_t speed,
    float32_t min,
    float32_t max,
    const char* format) {
    const bool changed = ImGui_DragFloatEx(
        id,
        value,
        speed,
        min,
        max,
        format != NULL ? format : "%.3f",
        ImGuiSliderFlags_AlwaysClamp);
    if(changed) {
        app_setting_changed(gui->app, column);
    }
    return changed;
}

// Text drawn over the last item, centered horizontally and offset up from its bottom
static void gui_ui_side_bar_overlay_text(
    gui_t* gui,
    const char* text,
    float32_t width,
    float32_t y) {
    const ImVec2 screen_pos = ImGui_GetCursorScreenPos();
    const ImVec2 text_size = ImGui_CalcTextSize(text);
    ImDrawList_AddText(
        ImGui_GetWindowDrawList(),
        (ImVec2){screen_pos.x + (width - text_size.x) / 2.0f, screen_pos.y - text_size.y - y},
        ImGui_GetColorU32ImVec4((ImVec4){1.0f, 1.0f, 1.0f, 1.0f}),
        text);
    UNUSED(gui);
}

static void gui_ui_side_bar_refresh_context(gui_t* gui) {
    if(!ImGui_BeginPopupContextItemEx("###refresh_context", ImGuiPopupFlags_MouseButtonRight)) {
        return;
    }
    const settings_t* settings = gui->app->settings;
    // TODO: refreshing, notifs check and update check
    ImGui_BeginDisabled(true);
    ImGui_Selectable(mdi_bell_badge_outline " Check notifs");
    ImGui_Selectable(mdi_reload_alert " Full Refresh");
    if(!settings->refresh_completed_games || !settings->refresh_archived_games) {
        ImGui_Separator();
        if(!settings->refresh_archived_games) {
            ImGui_Selectable(mdi_reload_alert " Full Refresh (incl. archived)");
        }
        if(!settings->refresh_completed_games) {
            ImGui_Selectable(mdi_reload_alert " Full Refresh (incl. completed)");
        }
        if(!settings->refresh_completed_games && !settings->refresh_archived_games) {
            ImGui_Selectable(mdi_reload_alert " Full Refresh (incl. everything)");
        }
    }
    ImGui_Separator();
    ImGui_Selectable(mdi_monitor_arrow_down_variant " Check for app updates");
    ImGui_EndDisabled();
    ImGui_Separator();
    if(ImGui_Selectable(mdi_information_outline " More info")) {
        gui_ui_msgbox_push(
            gui,
            msgbox_init(
                MSGBOX_LEVEL_INFO,
                "About refreshing",
                "Refreshing is the process by which F95Checker goes through your games and checks\n"
                "if they have received updates, aswell as syncing other game info.\n"
                "To keep it fast and smooth while avoiding excessive stress on F95zone servers, "
                "this\n"
                "is done using a dedicated F95Checker Cache API.\n"
                "\n"
                "This Cache API gets data from F95zone, parses the relevant details, then saves "
                "them for\n"
                "up to 7 days. To make sure you don't fall behind, it also monitors the F95zone "
                "Latest\n"
                "Updates to invalidate cache when games are updated / some details change. "
                "However,\n"
                "not all details are tracked by Latest Updates, so games are still periodically "
                "checked.\n"
                "There's a bit more complexity to it, but that's the gist of it. Check the OP / "
                "README for\n"
                "a more detailed explanation and all the caveats and behaviors.\n"
                "\n"
                "All this data can become quite large if you have lots of games (~2MiB for 100 "
                "games) so\n"
                "fetching everything at each refresh would be quite expensive. Instead F95Checker "
                "will\n"
                "ask the Cache API when each game last changed any of its details (which will also "
                "update\n"
                "the cache if needed) 10 games at a time, then fetch the full game details only for "
                "those\n"
                "that have changed since the last refresh.\n"
                "You can force full rechecks to fetch all cached game data again, either for single "
                "games\n"
                "or for the whole list, with the right click menu on the game and on the refresh "
                "button,\n"
                "but this usually should not be necessary."),
            NULL,
            0,
            NULL,
            NULL);
    }
    ImGui_EndPopup();
}

static void gui_ui_side_bar_refresh(gui_t* gui) {
    const float32_t width = ImGui_GetContentRegionAvail().x;
    const float32_t height = gui_ui_size(gui, 100.0f);
    // TODO: refresh progress bar, and hovered game image
    if(ImGui_ButtonEx("Refresh!", (ImVec2){width, height})) {
        // TODO: start refresh
    } else if(ImGui_IsItemHovered(ImGuiHoveredFlags_None)) {
        m_string_t text;
        m_string_init(text);
        gui_ui_timestamp_format(gui, gui->app->settings->last_successful_refresh, text);
        m_string_t label;
        m_string_init_printf(
            label,
            "Last refresh: %s",
            m_string_empty_p(text) ? "Never" : m_string_get_cstr(text));
        gui_ui_side_bar_overlay_text(
            gui,
            m_string_get_cstr(label),
            width,
            3.0f * gui->style->ItemSpacing.y);
        m_string_clear(label);
        m_string_clear(text);
    }
    gui_ui_side_bar_refresh_context(gui);
}

static void gui_ui_side_bar_background(gui_t* gui) {
    if(!gui_ui_side_bar_section(gui, "Background", false)) return;

    gui_ui_side_bar_label(
        gui,
        "BG mode:",
        "When in background mode, F95Checker hides the main window and only keeps the icon in the "
        "system tray. The main feature of background mode is periodic refreshing: your list will "
        "be automatically refreshed at regular intervals and you will receive a desktop "
        "notification if some updates / notifications have been found.");
    if(ImGui_ButtonEx("Switch", (ImVec2){gui_ui_side_bar_right_width(gui), 0.0f})) {
        gui_window_hide(gui);
    }

    // Python doesn't add spacing after the last section
    ImGui_PopItemWidth();
    ImGui_EndTable();
}

void gui_ui_side_bar(gui_t* gui) {
    gui_ui_side_bar_refresh(gui);

    ImGui_BeginChild("Settings", (ImVec2){0.0f, 0.0f}, ImGuiChildFlags_None, ImGuiWindowFlags_None);

    // TODO: Filter section

    gui_ui_side_bar_browser(gui);
    gui_ui_side_bar_extension(gui);
    gui_ui_side_bar_images(gui);
    gui_ui_side_bar_interface(gui);
    gui_ui_side_bar_labels(gui);
    gui_ui_side_bar_manage(gui);
    gui_ui_side_bar_proxy(gui);
    gui_ui_side_bar_refresh_settings(gui);
    gui_ui_side_bar_startup(gui);
    gui_ui_side_bar_style(gui);
    gui_ui_side_bar_tabs(gui);
    gui_ui_side_bar_background(gui);

    // TODO: donor DDL downloads

    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_EndChild();
}
