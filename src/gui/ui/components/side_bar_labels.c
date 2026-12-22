#include "_side_bar.h"

#define LABELS_MAX (63)

typedef struct {
    gui_t* gui;
    label_id_t id;
} gui_label_remove_t;

// By id, the label could be removed some other way in the meantime
static void gui_ui_side_bar_label_remove_now(void* ctx) {
    gui_label_remove_t* remove = ctx;
    for each(label_t*, label, label_list_t, remove->gui->app->labels) {
        if((*label)->id == remove->id) {
            app_label_delete(remove->gui->app, *label);
            break;
        }
    }
    free(remove);
}

static void gui_ui_side_bar_label_remove_soon(gui_t* gui, void* ctx) {
    gui_label_remove_t* copy = malloc(sizeof(gui_label_remove_t));
    *copy = *(gui_label_remove_t*)ctx;
    copy->gui = gui;
    plat_run_soon(gui_ui_side_bar_label_remove_now, copy);
}

// Removed once the frame is done, the labels are being drawn
static void gui_ui_side_bar_label_remove(gui_t* gui, label_ptr label) {
    gui_label_remove_t* remove = malloc(sizeof(gui_label_remove_t));
    *remove = (gui_label_remove_t){.gui = gui, .id = label->id};
    if(!gui->app->settings->confirm_on_remove) {
        plat_run_soon(gui_ui_side_bar_label_remove_now, remove);
        return;
    }

    m_string_t message;
    m_string_init_printf(
        message,
        "You are removing this label from your list:\n%s\nAre you sure you want to do this?",
        m_string_get_cstr(label->name));
    const gui_popup_button_t buttons[] = {
        {.text = mdi_check " Yes", .func = gui_ui_side_bar_label_remove_soon, .ctx = remove},
        {.text = mdi_cancel " No"},
    };
    gui_ui_msgbox_push(
        gui,
        msgbox_init(MSGBOX_LEVEL_WARN, "Remove label", m_string_get_cstr(message)),
        buttons,
        ARRAY_LEN(buttons),
        remove,
        free);
    m_string_clear(message);
}

// Dragging the sort button over the previous or next label swaps them
static void gui_ui_side_bar_label_sort(
    gui_t* gui,
    label_ptr label,
    label_ptr prev,
    label_ptr next,
    label_ptr* move,
    label_ptr* move_after) {
    const float32_t frame_height = ImGui_GetFrameHeight();
    char id[32];
    snprintf(id, sizeof(id), mdi_sort "###label_sort_%d", label->id);
    ImGui_ButtonEx(id, (ImVec2){frame_height, 0.0f});
    if(!ImGui_IsItemActive()) return;

    const ImVec2 mouse_pos = ImGui_GetMousePos();
    const ImVec2 rect_min = ImGui_GetItemRectMin();
    const ImVec2 rect_max = ImGui_GetItemRectMax();
    if(prev != NULL && rect_min.y > 0.0f && mouse_pos.y < rect_min.y) {
        if(ImGui_GetMouseDragDelta(ImGuiMouseButton_Left, -1.0f).y < 0.0f) {
            *move = prev;
            *move_after = label;
        }
        ImGui_ResetMouseDragDeltaEx(ImGuiMouseButton_Left);
    } else if(next != NULL && rect_max.y > 0.0f && mouse_pos.y > rect_max.y) {
        if(ImGui_GetMouseDragDelta(ImGuiMouseButton_Left, -1.0f).y > 0.0f) {
            *move = label;
            *move_after = next;
        }
        ImGui_ResetMouseDragDeltaEx(ImGuiMouseButton_Left);
    }

    const float32_t half_spacing = gui->style->ItemSpacing.y / 2.0f;
    ImDrawList_AddRectFilled(
        ImGui_GetWindowDrawList(),
        (ImVec2){ImGui_GetWindowPos().x, rect_min.y - half_spacing},
        (ImVec2){ImGui_GetWindowPos().x + ImGui_GetWindowWidth(), rect_max.y + half_spacing},
        ImGui_GetColorU32ImVec4(gui_ui_color_alpha(gui, gui->app->settings->style_accent, 0.5f)));
}

static void gui_ui_side_bar_label_row(
    gui_t* gui,
    label_ptr label,
    label_ptr prev,
    label_ptr next,
    label_ptr* move,
    label_ptr* move_after) {
    const float32_t frame_height = ImGui_GetFrameHeight();
    char id[48];

    gui_ui_side_bar_label_sort(gui, label, prev, next, move, move_after);
    ImGui_SameLine();

    // TODO: add a filter for the label
    ImGui_BeginDisabled(true);
    snprintf(id, sizeof(id), mdi_filter_plus_outline "###label_filter_%d", label->id);
    ImGui_ButtonEx(id, (ImVec2){frame_height, 0.0f});
    ImGui_EndDisabled();
    ImGui_SameLine();

    snprintf(id, sizeof(id), "###label_color_%d", label->id);
    if(ImGui_ColorEdit3(id, &label->color.x, ImGuiColorEditFlags_NoInputs)) {
        label->color.w = 1.0f;
        app_label_changed(gui->app, label, DB_LABELS_COLUMN_color);
    }
    ImGui_SameLine();

    const bool show_remove = gui->app->settings->show_remove_btn;
    ImGui_SetNextItemWidth(show_remove ? -(frame_height + gui->style->ItemSpacing.x) : -FLT_MIN);
    snprintf(id, sizeof(id), "###label_name_%d", label->id);
    if(gui_ui_input_text(gui, id, "Label name", label->name, ImGuiInputTextFlags_None)) {
        app_label_changed(gui->app, label, DB_LABELS_COLUMN_name);
    }
    snprintf(id, sizeof(id), "###label_name_%d_context", label->id);
    if(ImGui_BeginPopupContextItemEx(id, ImGuiPopupFlags_MouseButtonRight)) {
        if(gui_ui_text_context(gui, label->name, true)) {
            app_label_changed(gui->app, label, DB_LABELS_COLUMN_name);
        }
        if(ImGui_Selectable(mdi_trash_can_outline " Remove")) {
            gui_ui_side_bar_label_remove(gui, label);
        }
        ImGui_EndPopup();
    }

    if(show_remove) {
        ImGui_SameLine();
        snprintf(id, sizeof(id), mdi_trash_can_outline "###label_remove_%d", label->id);
        if(ImGui_ButtonEx(id, (ImVec2){frame_height, 0.0f})) {
            gui_ui_side_bar_label_remove(gui, label);
        }
    }
}

static void gui_ui_side_bar_labels(gui_t* gui) {
    label_ptr move = NULL;
    label_ptr move_after = NULL;
    label_ptr prev = NULL;
    label_list_it_t it;
    for(label_list_it(it, gui->app->labels); !label_list_end_p(it); label_list_next(it)) {
        label_ptr label = *label_list_ref(it);
        label_list_it_t next_it;
        label_list_it_set(next_it, it);
        label_list_next(next_it);
        label_ptr next = label_list_end_p(next_it) ? NULL : *label_list_ref(next_it);
        gui_ui_side_bar_label_row(gui, label, prev, next, &move, &move_after);
        prev = label;
    }
    if(move != NULL) {
        app_label_move_after(gui->app, move, move_after);
    }

    if(ImGui_ButtonEx(mdi_plus " New label", (ImVec2){-FLT_MIN, 0.0f})) {
        if(label_list_size(gui->app->labels) >= LABELS_MAX) {
            gui_ui_msgbox_push(
                gui,
                msgbox_init(
                    MSGBOX_LEVEL_WARN,
                    "Alert!",
                    "You have reached the maximum number (63) of labels."),
                NULL,
                0,
                NULL,
                NULL);
        } else {
            app_label_create(gui->app);
        }
    }
}

static const side_bar_row_t rows[] = {
    {
        .type = SIDE_BAR_ROW_WIDE,
        .label = "Labels",
        .tooltip = "Name, color, order and remove labels",
        .draw = gui_ui_side_bar_labels,
    },
};
SIDE_BAR_SECTION(side_bar_labels, "Labels", rows);
