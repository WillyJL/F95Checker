#include "../_ui.h"

#include "_games_list.h"

static const ImGuiDragDropFlags
    gui_ui_game_hitbox_drag_drop_flags = ImGuiDragDropFlags_AcceptPeekOnly |
                                         ImGuiDragDropFlags_SourceAllowNullID |
                                         ImGuiDragDropFlags_SourceNoPreviewTooltip;

static size_t gui_ui_game_hitbox_manual_sort_find(game_ptr_array_ptr list, game_id_t id) {
    for(size_t i = 0; i < game_ptr_array_size(list); i++) {
        if((*game_ptr_array_get(list, i))->id == id) return i;
    }
    return SIZE_MAX;
}

static void gui_ui_game_hitbox_click(gui_t* gui, game_t* game, game_ptr_array_ptr shown) {
    game_selection_t* selection = &gui->ui_state.selection;
    if(ImGui_IsKeyDown(ImGuiKey_LeftShift)) {
        game_selection_range(selection, shown, game->id);
    } else if(ImGui_IsKeyDown(ImGuiKey_LeftCtrl)) {
        game_selection_set(selection, game->id, !game_selection_contains(selection, game->id));
    } else if(game_selection_count(selection) > 0) {
        game_selection_reset(selection);
    } else {
        gui_ui_game_info_open(gui, game, shown);
    }
}

void gui_ui_game_hitbox_events(gui_t* gui, game_t* game, game_ptr_array_ptr shown, bool drag_drop) {
    // Acts on release, so starting a drag can still cancel it
    if(ImGui_IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
        // TODO: remember hovered game for the sidebar image
        if(ImGui_IsItemClicked()) {
            gui->ui_state.game_hitbox_click = true;
        }
        if(gui->ui_state.game_hitbox_click && !ImGui_IsMouseDown(ImGuiMouseButton_Left)) {
            gui->ui_state.game_hitbox_click = false;
            gui_ui_game_hitbox_click(gui, game, shown);
        }
    }

    // Dragging over other games swaps them right away when sorting manually
    if(ImGui_BeginDragDropSource(gui_ui_game_hitbox_drag_drop_flags)) {
        gui->ui_state.game_hitbox_click = false;
        ImGui_SetDragDropPayload("manual_swap", &game->id, sizeof(game->id), ImGuiCond_None);
        ImGui_EndDragDropSource();
    }
    const bool manual_sort = gui->ui_state.columns_enabled[GAMES_LIST_COLUMN_MANUAL_SORT];
    if(drag_drop && manual_sort && ImGui_BeginDragDropTarget()) {
        const ImGuiPayload* payload = ImGui_AcceptDragDropPayload(
            "manual_swap",
            gui_ui_game_hitbox_drag_drop_flags);
        if(payload != NULL) {
            game_ptr_array_ptr list = gui->app->settings->manual_sort_list;
            const size_t from = gui_ui_game_hitbox_manual_sort_find(
                list,
                *(const game_id_t*)payload->Data);
            const size_t to = gui_ui_game_hitbox_manual_sort_find(list, game->id);
            if(from != SIZE_MAX && to != SIZE_MAX && from != to) {
                game_ptr_array_swap_at(list, from, to);
                app_setting_changed(gui->app, DB_SETTINGS_COLUMN_manual_sort_list);
                gui->ui_state.need_game_index_rebuild = true;
            }
        }
        ImGui_EndDragDropTarget();
    }

    // The menu stays usable while other popups open on top of it
    if((gui_ui_is_topmost(gui) || ImGui_IsPopupOpen("###game_context", ImGuiPopupFlags_None)) &&
       ImGui_BeginPopupContextItemEx("###game_context", ImGuiPopupFlags_MouseButtonRight)) {
        const bool selected = game_selection_contains(&gui->ui_state.selection, game->id);
        gui_ui_game_context_menu(gui, selected ? NULL : game);
        ImGui_EndPopup();
    }
}

ImU32 gui_ui_game_selected_color(gui_t* gui) {
    const ImColor4 accent = gui->style->Colors[ImGuiCol_ButtonHovered];
    return ImGui_GetColorU32ImVec4(gui_ui_color_alpha(gui, accent, accent.w * 0.5f));
}

ImU32 gui_ui_game_hovered_color(gui_t* gui, bool active) {
    const ImColor4 hover = gui->style
                               ->Colors[active ? ImGuiCol_HeaderActive : ImGuiCol_HeaderHovered];
    return ImGui_GetColorU32ImVec4(gui_ui_color_alpha(gui, hover, hover.w * 0.25f));
}
