#include "_side_bar.h"
#include "gui/images.h"

#include <ctype.h>

#include "../ui.h"
#include "gui/background.h"
#include "gui/window.h"

const side_bar_section_t* const side_bar_sections[] = {
    &side_bar_library,
    &side_bar_labels,
    &side_bar_interface,
    &side_bar_images,
    &side_bar_refresh,
    &side_bar_background,
    &side_bar_network,
    &side_bar_browser,
    &side_bar_files,
    &side_bar_data,
};
const size_t side_bar_sections_count = ARRAY_LEN(side_bar_sections);

#define SIDE_BAR_ROWS_MAX (64)

float32_t gui_ui_side_bar_right_width(gui_t* gui) {
    return gui_ui_size(gui, 90.0f);
}

static bool gui_ui_side_bar_contains(const char* text, const char* word, size_t len) {
    for(const char* t = text; *t != '\0'; t++) {
        size_t i = 0;
        while(
            i < len && t[i] != '\0' &&
            tolower((unsigned char)t[i]) == tolower((unsigned char)word[i])) {
            i++;
        }
        if(i == len) return true;
    }
    return false;
}

bool gui_ui_side_bar_search_match(const char* query, const char* const* texts, size_t count) {
    for(const char* word = query; *word != '\0';) {
        if(*word == ' ') {
            word++;
            continue;
        }
        const char* end = word;
        while(*end != '\0' && *end != ' ') {
            end++;
        }
        bool found = false;
        for(size_t i = 0; i < count && !found; i++) {
            found = texts[i] != NULL &&
                    gui_ui_side_bar_contains(texts[i], word, (size_t)(end - word));
        }
        if(!found) return false;
        word = end;
    }
    return true;
}

static bool gui_ui_side_bar_row_shown(
    gui_t* gui,
    const side_bar_section_t* section,
    const side_bar_row_t* group,
    const side_bar_row_t* row,
    const char* query) {
    if(row->hidden != NULL && row->hidden(gui)) return false;
    const char* texts[] = {
        section->name,
        group != NULL ? group->label : NULL,
        row->label,
        row->tooltip,
        row->button,
    };
    return gui_ui_side_bar_search_match(query, texts, ARRAY_LEN(texts));
}

static bool gui_ui_side_bar_table_begin(gui_t* gui, size_t index) {
    char id[32];
    snprintf(id, sizeof(id), "###rows_%zu", index);
    if(!ImGui_BeginTable(id, 2, ImGuiTableFlags_NoClip)) return false;
    const float32_t right_width = gui_ui_side_bar_right_width(gui);
    ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
    ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui_TableNextRow();
    ImGui_TableSetColumnIndex(1);
    ImGui_Dummy((ImVec2){right_width, 1.0f});
    ImGui_PushItemWidth(right_width);
    return true;
}

static void gui_ui_side_bar_table_end() {
    ImGui_PopItemWidth();
    ImGui_EndTable();
}

// Returns true if the setting changed
static bool gui_ui_side_bar_control(gui_t* gui, const side_bar_row_t* row) {
    void* value = (uint8_t*)gui->app->settings + row->offset;
    const float32_t right_width = gui_ui_side_bar_right_width(gui);
    const float32_t square_offset = right_width - ImGui_GetFrameHeight();

    switch(row->type) {
    case SIDE_BAR_ROW_CHECKBOX:
        ImGui_SetCursorPosX(ImGui_GetCursorPosX() + square_offset);
        return gui_ui_checkbox(gui, row->id, value);
    case SIDE_BAR_ROW_DRAG_INT:
        return ImGui_DragIntEx(
            row->id,
            value,
            row->speed,
            (int32_t)row->min,
            (int32_t)row->max,
            row->format != NULL ? row->format : "%d",
            ImGuiSliderFlags_AlwaysClamp);
    case SIDE_BAR_ROW_DRAG_FLOAT:
        return ImGui_DragFloatEx(
            row->id,
            value,
            row->speed,
            row->min,
            row->max,
            row->format != NULL ? row->format : "%.3f",
            ImGuiSliderFlags_AlwaysClamp);
    case SIDE_BAR_ROW_COLOR: {
        ImColor4* color = value;
        ImGui_SetCursorPosX(ImGui_GetCursorPosX() + square_offset);
        if(!ImGui_ColorEdit3(row->id, &color->x, ImGuiColorEditFlags_NoInputs)) return false;
        color->w = 1.0f;
        gui_ui_apply_styles(gui);
        return true;
    }
    case SIDE_BAR_ROW_TEXT: {
        bool changed = gui_ui_input_text(gui, row->id, row->hint, value, row->flags);
        if(!(row->flags & ImGuiInputTextFlags_Password) &&
           ImGui_BeginPopupContextItemEx("###context", ImGuiPopupFlags_MouseButtonRight)) {
            changed = gui_ui_text_context_ex(gui, value, true, row->icons) || changed;
            ImGui_EndPopup();
        }
        return changed;
    }
    case SIDE_BAR_ROW_BUTTON:
        if(ImGui_ButtonEx(row->button, (ImVec2){right_width, 0.0f}) && row->action != NULL) {
            row->action(gui);
        }
        return false;
    case SIDE_BAR_ROW_CUSTOM:
        row->draw(gui);
        return false;
    default:
        return false;
    }
}

static void gui_ui_side_bar_row(gui_t* gui, const side_bar_row_t* row) {
    const bool disabled = row->disabled != NULL && row->disabled(gui);
    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_BeginDisabled(disabled);
    ImGui_AlignTextToFramePadding();
    ImGui_TextUnformatted(row->label);
    if(row->tooltip != NULL) {
        ImGui_SameLine();
        gui_ui_hover_text(gui, row->tooltip, "(?)", false);
    }
    ImGui_TableNextColumn();
    if(gui_ui_side_bar_control(gui, row)) {
        app_setting_changed(gui->app, row->column);
        if(row->action != NULL) {
            row->action(gui);
        }
    }
    ImGui_EndDisabled();
}

// Drawn outside the table so it wraps at the full width
static void gui_ui_side_bar_info(gui_t* gui, const side_bar_row_t* row) {
    const bool disabled = row->disabled != NULL && row->disabled(gui);
    ImGui_BeginDisabled(disabled);
    m_string_t info;
    m_string_init(info);
    row->info(gui, info);
    ImGui_TextWrapped("%s %s", row->label, m_string_get_cstr(info));
    m_string_clear(info);
    ImGui_EndDisabled();
}

// Returns true if anything was shown
static bool gui_ui_side_bar_section(
    gui_t* gui,
    const side_bar_section_t* section,
    const char* query) {
    plat_assert(section->rows_count <= SIDE_BAR_ROWS_MAX);
    bool shown[SIDE_BAR_ROWS_MAX];
    size_t shown_count = 0;
    const side_bar_row_t* group = NULL;
    size_t group_index = 0;
    for(size_t i = 0; i < section->rows_count; i++) {
        const side_bar_row_t* row = &section->rows[i];
        shown[i] = false;
        if(row->type == SIDE_BAR_ROW_GROUP) {
            group = row;
            group_index = i;
            continue;
        }
        if(gui_ui_side_bar_row_shown(gui, section, group, row, query)) {
            shown[i] = true;
            shown_count++;
            if(group != NULL) {
                shown[group_index] = true;
            }
        }
    }
    if(shown_count == 0) return false;

    // Searching opens all sections, with separate ids to keep how they were left
    bool open;
    if(query[0] != '\0') {
        char label[64];
        snprintf(label, sizeof(label), "%s###search_%s", section->name, section->name);
        ImGui_SetNextItemOpen(true, ImGuiCond_Always);
        open = ImGui_CollapsingHeader(label, ImGuiTreeNodeFlags_None);
    } else {
        open = ImGui_CollapsingHeader(section->name, ImGuiTreeNodeFlags_None);
    }
    if(!open) return true;

    ImGui_PushID(section->name);
    ImGui_IndentEx(gui->style->IndentSpacing * 0.5f);
    bool table = false;
    for(size_t i = 0; i < section->rows_count; i++) {
        if(!shown[i]) continue;
        const side_bar_row_t* row = &section->rows[i];
        if(row->type == SIDE_BAR_ROW_GROUP || row->type == SIDE_BAR_ROW_WIDE ||
           row->type == SIDE_BAR_ROW_INFO) {
            if(table) {
                gui_ui_side_bar_table_end();
                table = false;
            }
            if(row->type == SIDE_BAR_ROW_GROUP) {
                ImGui_Spacing();
                ImGui_SeparatorText(row->label);
                ImGui_SetCursorPosY(ImGui_GetCursorPosY() - gui->style->ItemSpacing.y);
            } else {
                ImGui_PushIDInt((int32_t)i);
                if(row->type == SIDE_BAR_ROW_INFO) {
                    gui_ui_side_bar_info(gui, row);
                } else {
                    row->draw(gui);
                }
                ImGui_PopID();
            }
            continue;
        }
        if(!table) {
            table = gui_ui_side_bar_table_begin(gui, i);
            if(!table) continue;
        }
        ImGui_PushIDInt((int32_t)i);
        gui_ui_side_bar_row(gui, row);
        ImGui_PopID();
    }
    if(table) {
        gui_ui_side_bar_table_end();
    }
    ImGui_UnindentEx(gui->style->IndentSpacing * 0.5f);
    ImGui_PopID();
    ImGui_Spacing();
    return true;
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
    if(ImGui_Selectable(mdi_bell_badge_outline " Check notifs")) {
        gui_notifs_check(gui);
    }
    if(ImGui_Selectable(mdi_reload_alert " Full Refresh")) {
        gui_refresh(gui, NULL, 0, APP_REFRESH_FULL);
    }
    if(!settings->refresh_completed_games || !settings->refresh_archived_games) {
        ImGui_Separator();
        if(!settings->refresh_archived_games) {
            if(ImGui_Selectable(mdi_reload_alert " Full Refresh (incl. archived)")) {
                gui_refresh(gui, NULL, 0, APP_REFRESH_FULL | APP_REFRESH_ARCHIVED);
            }
        }
        if(!settings->refresh_completed_games) {
            if(ImGui_Selectable(mdi_reload_alert " Full Refresh (incl. completed)")) {
                gui_refresh(gui, NULL, 0, APP_REFRESH_FULL | APP_REFRESH_COMPLETED);
            }
        }
        if(!settings->refresh_completed_games && !settings->refresh_archived_games) {
            if(ImGui_Selectable(mdi_reload_alert " Full Refresh (incl. everything)")) {
                gui_refresh(
                    gui,
                    NULL,
                    0,
                    APP_REFRESH_FULL | APP_REFRESH_ARCHIVED | APP_REFRESH_COMPLETED);
            }
        }
    }
    ImGui_Separator();
    ImGui_BeginDisabled(true);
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

static void gui_ui_side_bar_refresh_progress(gui_t* gui, float32_t width, float32_t height) {
    const app_refresh_t* refresh = &gui->app->refresh;
    // The start counts as a step like Python, so it's never 0 of 0. Short of full until every step
    // is done, it can wait a while on the last ones.
    const int32_t percent_value = refresh->active ?
                                      gui_ui_percent(refresh->progress + 1, refresh->total + 1) :
                                      100;
    const float32_t ratio = refresh->active && percent_value < 100 ?
                                MIN((float32_t)(refresh->progress + 1) /
                                        (float32_t)(refresh->total + 1),
                                    0.99f) :
                                1.0f;
    gui->ui_state.refresh_ratio_smooth += (ratio - gui->ui_state.refresh_ratio_smooth) *
                                          gui->io->DeltaTime * 8.0f;
    ImGui_ProgressBar(gui->ui_state.refresh_ratio_smooth, (ImVec2){width, height}, "");
    if(ImGui_IsItemClicked()) {
        app_refresh_cancel(gui->app);
    }
    if(refresh->active && ImGui_IsItemHovered(ImGuiHoveredFlags_None)) {
        gui_ui_side_bar_overlay_text(
            gui,
            "Click to cancel!",
            width,
            3.0f * gui->style->ItemSpacing.y);
    }
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", percent_value);
    const float32_t text_height = ImGui_CalcTextSize(percent).y;
    gui_ui_side_bar_overlay_text(
        gui,
        percent,
        width,
        (height - text_height) / 2.0f + gui->style->ItemSpacing.y);
}

// Cover of the game hovered in the list, like Python
static bool gui_ui_side_bar_hovered_image(gui_t* gui, float32_t width, float32_t height) {
    game_t* const* game = game_ptr_dict_get(gui->app->games, gui->ui_state.hovered_game);
    if(game == NULL) return false;
    switch(gui_images_use(gui, (*game)->id, NULL)) {
    case GUI_IMAGE_MISSING:
        ImGui_ButtonEx("Image missing!", (ImVec2){width, height});
        break;
    case GUI_IMAGE_ERROR:
        ImGui_ButtonEx("Invalid image!", (ImVec2){width, height});
        break;
    case GUI_IMAGE_LOADING:
    case GUI_IMAGE_READY:
        gui_ui_game_image(
            gui,
            *game,
            (ImVec2){width, height},
            gui_ui_size(gui, gui->app->settings->style_corner_radius),
            ImDrawFlags_RoundCornersAll);
        break;
    }
    return true;
}

static void gui_ui_side_bar_refresh(gui_t* gui) {
    const float32_t width = ImGui_GetContentRegionAvail().x;
    const float32_t height = gui_ui_size(gui, 100.0f);
    const app_refresh_t* refresh = &gui->app->refresh;
    if(refresh->active) {
        gui->ui_state.refresh_bar_shown = true;
    } else if(refresh->failed || gui->ui_state.refresh_ratio_smooth >= 0.99f) {
        gui->ui_state.refresh_bar_shown = false;
    }
    if(gui->ui_state.refresh_bar_shown) {
        gui_ui_side_bar_refresh_progress(gui, width, height);
        return;
    }
    if(gui_ui_side_bar_hovered_image(gui, width, height)) return;
    if(ImGui_ButtonEx("Refresh!", (ImVec2){width, height})) {
        gui_refresh(gui, NULL, 0, 0);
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

// The icon is drawn in the padding before the text, so the cursor doesn't sit to its left
static void gui_ui_side_bar_search(gui_t* gui) {
    const ImVec2 padding = gui->style->FramePadding;
    const float32_t icon_width = ImGui_CalcTextSize(mdi_magnify).x;
    ImGui_SetNextItemWidth(-FLT_MIN);
    ImGui_PushStyleVarX(
        ImGuiStyleVar_FramePadding,
        padding.x + icon_width + gui->style->ItemInnerSpacing.x);
    gui_ui_input_text_ex(
        gui,
        "###settings_search",
        "Search settings",
        gui->ui_state.settings_search,
        ImGuiInputTextFlags_EscapeClearsAll,
        true);
    ImGui_PopStyleVar();
    const ImVec2 min = ImGui_GetItemRectMin();
    ImDrawList_AddText(
        ImGui_GetWindowDrawList(),
        (ImVec2){min.x + padding.x, min.y + padding.y},
        ImGui_GetColorU32(ImGuiCol_TextDisabled),
        mdi_magnify);
    if(ImGui_BeginPopupContextItemEx(
           "###settings_search_context",
           ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_text_context_ex(gui, gui->ui_state.settings_search, true, false);
        ImGui_EndPopup();
    }
}

#if PLAT_OS == PLAT_OS_LINUX
#define SIDE_BAR_NO_TRAY_HINT                                                                   \
    " It needs libayatana-appindicator or libappindicator to be installed, and a desktop that " \
    "shows tray icons."
#else
#define SIDE_BAR_NO_TRAY_HINT ""
#endif

static void gui_ui_side_bar_background_switch(gui_t* gui) {
    ImGui_Spacing();
    // Only the tray could show the window again
    const bool tray = gui->tray != NULL;
    ImGui_BeginDisabled(!tray);
    if(ImGui_ButtonEx(mdi_tray_arrow_down " Switch to background mode", (ImVec2){-FLT_MIN, 0.0f})) {
        gui_window_hide(gui);
    }
    ImGui_EndDisabled();
    gui_ui_hover_text(
        gui,
        tray ? "When in background mode, F95Checker hides the main window and only keeps the icon "
               "in the system tray. The main feature of background mode is periodic refreshing: "
               "your list will be automatically refreshed at regular intervals and you will "
               "receive a desktop notification if some updates / notifications have been found." :
               "Background mode is unavailable, as the system tray icon couldn't be "
               "created." SIDE_BAR_NO_TRAY_HINT,
        NULL,
        false);
}

void gui_ui_side_bar(gui_t* gui) {
    gui_ui_side_bar_refresh(gui);
    gui_ui_side_bar_search(gui);

    ImGui_BeginChild("Settings", (ImVec2){0.0f, 0.0f}, ImGuiChildFlags_None, ImGuiWindowFlags_None);

    // TODO: Filter section

    const char* query = m_string_get_cstr(gui->ui_state.settings_search);
    bool any = false;
    for(size_t i = 0; i < side_bar_sections_count; i++) {
        any = gui_ui_side_bar_section(gui, side_bar_sections[i], query) || any;
    }
    if(!any) {
        ImGui_TextDisabled("No settings found");
    }

    gui_ui_side_bar_background_switch(gui);

    gui_ui_side_bar_downloads(gui);

    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_EndChild();
}
