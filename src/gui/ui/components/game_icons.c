#include "../_ui.h"

#include <plat/_plat_app.h>

void gui_ui_game_archived_icon(gui_t* gui, game_t* game) {
    ImGui_TextDisabled(mdi_archive);
    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle) ||
       (ImGui_IsKeyDown(ImGuiKey_LeftAlt) && ImGui_IsItemClicked())) {
        game->archived = false;
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_archived);
    } else if(gui->app->settings->quick_filters && ImGui_IsItemClicked()) {
        // TODO: add archived filter
    }
    if(ImGui_BeginItemTooltip()) {
        ImGui_TextUnformatted("This game is archived!");
        ImGui_TextDisabled(
            "In this state you won't receive update notifications for\n"
            "this game and it will stay at the bottom of the list.");
        ImGui_TextUnformatted(
            "To unarchive it:\n"
            "" mdi_menu_right " Middle click\n"
            "" mdi_menu_right " Alt + Left click");
        ImGui_EndTooltip();
    }
}

void gui_ui_game_updated_icon(gui_t* gui, game_t* game) {
    ImGui_TextColored((ImColor4){0.85f, 0.85f, 0.00f, 1}, mdi_star_circle);
    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle) ||
       (ImGui_IsKeyDown(ImGuiKey_LeftAlt) && ImGui_IsItemClicked())) {
        game->updated = false;
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_updated);
    } else if(gui->app->settings->quick_filters && ImGui_IsItemClicked()) {
        // TODO: add updated filter
    }
    if(ImGui_BeginItemTooltip()) {
        ImGui_TextUnformatted("This game has been updated!");
        ImGui_TextDisabled("Installed:");
        ImGui_SameLine();
        ImGui_TextUnformatted(
            m_string_empty_p(game->installed) ? "N/A" : m_string_get_cstr(game->installed));
        ImGui_TextDisabled("Latest:");
        ImGui_SameLine();
        ImGui_TextUnformatted(m_string_get_cstr(game->version));
        ImGui_TextUnformatted(
            "To remove this update marker:\n"
            "" mdi_menu_right " Middle click\n"
            "" mdi_menu_right " Alt + Left click\n"
            "" mdi_menu_right " Mark game as installed");
        ImGui_EndTooltip();
    }
}

void gui_ui_game_unknown_tags_icon(gui_t* gui, game_t* game) {
    ImGui_TextColored((ImColor4){1.00f, 0.65f, 0.00f, 1}, mdi_progress_tag);
    if(ImGui_IsItemClickedEx(ImGuiMouseButton_Middle) ||
       (ImGui_IsKeyDown(ImGuiKey_LeftAlt) && ImGui_IsItemClicked())) {
        game->unknown_tags_flag = false;
        app_game_changed(gui->app, game, DB_GAMES_COLUMN_unknown_tags_flag);
    } else if(ImGui_IsKeyDown(ImGuiKey_LeftShift) && ImGui_IsItemClicked()) {
        m_string_t unknown_tags;
        m_string_init(unknown_tags);
        for each(m_string_t*, unknown_tag, m_string_list_t, game->unknown_tags) {
            if(!m_string_empty_p(unknown_tags)) {
                m_string_cat(unknown_tags, ", ");
            }
            m_string_cat(unknown_tags, *unknown_tag);
        }
        ImGui_SetClipboardText(m_string_get_cstr(unknown_tags));
        m_string_clear(unknown_tags);
    } else if(gui->app->settings->quick_filters && ImGui_IsItemClicked()) {
        // TODO: add unknown tags filter
    }
    if(ImGui_BeginItemTooltip()) {
        ImGui_PushStyleVarImVec2(ImGuiStyleVar_ItemSpacing, (ImVec2){0, 0});
        ImGui_TextUnformatted("This game has new tags " PLAT_APP_NAME " did not recognize:");
        for each(m_string_t*, unknown_tag, m_string_list_t, game->unknown_tags) {
            ImGui_TextDisabled(" - %s", m_string_get_cstr(*unknown_tag));
        }
        ImGui_PopStyleVar();
        ImGui_Spacing();
        ImGui_TextUnformatted(
            "To copy these new tags:\n"
            "" mdi_menu_right " Shift + Left click\n"
            "" mdi_menu_right " Use Copy button in Tags section");
        ImGui_TextUnformatted(
            "To hide this unknown tags marker:\n"
            "" mdi_menu_right " Middle click\n"
            "" mdi_menu_right " Alt + Left click");
        ImGui_EndTooltip();
    }
}

void gui_ui_game_notes_icon(gui_t* gui, game_t* game) {
    UNUSED(gui);
    ImGui_TextColored((ImColor4){0.85f, 0.20f, 0.85f, 1}, mdi_draw_pen);
    if(ImGui_BeginItemTooltip()) {
        ImGui_TextDisabled("Notes:");
        ImGui_TextUnformatted(m_string_get_cstr(game->notes));
        ImGui_EndTooltip();
    }
    // TODO: quick filter for this too?
}

void gui_ui_game_icons(gui_t* gui, game_t* game) {
    if(game->archived) {
        gui_ui_game_archived_icon(gui, game);
        ImGui_SameLine();
    } else if(game->updated) {
        gui_ui_game_updated_icon(gui, game);
        ImGui_SameLine();
    }
    if(game->unknown_tags_flag) {
        gui_ui_game_unknown_tags_icon(gui, game);
        ImGui_SameLine();
    }
    if(!m_string_empty_p(game->notes)) {
        gui_ui_game_notes_icon(gui, game);
        ImGui_SameLine();
    }
}
