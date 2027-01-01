#include "../_ui.h"

#include "_file_picker.h"

#include <cwalk.h>
#include <dcimgui/dcimgui_internal.h>

#define GUI_FILE_PICKER_REFRESH_INTERVAL (2.0f)

void gui_file_listing_init(gui_file_listing_t* listing) {
    m_string_init(listing->dir);
    gui_file_entry_array_init(listing->entries);
    listing->error = false;
    m_string_list_init(listing->drives);
}

void gui_file_listing_clear(gui_file_listing_t* listing) {
    m_string_clear(listing->dir);
    gui_file_entry_array_clear(listing->entries);
    m_string_list_clear(listing->drives);
}

static SDL_PathType gui_file_listing_path_type(const char* path) {
    SDL_PathInfo info;
    if(!SDL_GetPathInfo(path, &info)) return SDL_PATHTYPE_NONE;
    return info.type;
}

// Absolute and normalized, false if it doesn't fit
static bool gui_file_listing_absolute(const char* path, m_string_ptr out) {
    char* cwd = SDL_GetCurrentDirectory();
    char buf[4096];
    const size_t size = cwk_path_get_absolute(cwd != NULL ? cwd : "/", path, buf, sizeof(buf));
    SDL_free(cwd);
    if(size >= sizeof(buf)) return false;
    m_string_set_cstr(out, buf);
    return true;
}

static SDL_EnumerationResult SDLCALL
    gui_file_listing_add(void* userdata, const char* dirname, const char* fname) {
    gui_file_entry_array_ptr entries = userdata;
    m_string_t path;
    m_string_init_printf(path, "%s%s", dirname, fname);
    const SDL_PathType type = gui_file_listing_path_type(m_string_get_cstr(path));
    m_string_clear(path);

    gui_file_entry_t* entry = gui_file_entry_array_push_new(entries);
    m_string_set_cstr((*entry)->name, fname);
    (*entry)->dir = type == SDL_PATHTYPE_DIRECTORY;
#if PLAT_OS == PLAT_OS_MACOS
    // App bundles are folders, but are picked like files
    const size_t len = strlen(fname);
    if((*entry)->dir && len > 4 && strcmp(fname + len - 4, ".app") == 0) {
        (*entry)->dir = false;
    }
#endif
    return SDL_ENUM_CONTINUE;
}

static int gui_file_listing_cmp(const void* a, const void* b) {
    const gui_file_entry_t* entry_a = a;
    const gui_file_entry_t* entry_b = b;
    if((*entry_a)->dir != (*entry_b)->dir) return (*entry_a)->dir ? -1 : 1;
    const int cmp = SDL_strcasecmp(
        m_string_get_cstr((*entry_a)->name),
        m_string_get_cstr((*entry_b)->name));
    if(cmp != 0) return cmp;
    return m_string_cmp((*entry_a)->name, (*entry_b)->name);
}

void gui_file_listing_load(gui_file_listing_t* listing, const char* requested, const char* current) {
    gui_file_entry_array_reset(listing->entries);
    m_string_list_reset(listing->drives);
    listing->error = false;

    m_string_t dir;
    m_string_init(dir);
    SDL_PathType type = SDL_PATHTYPE_NONE;
    if(requested != NULL && requested[0] != '\0' && gui_file_listing_absolute(requested, dir)) {
        type = gui_file_listing_path_type(m_string_get_cstr(dir));
    }
    if(type == SDL_PATHTYPE_FILE) {
        size_t length;
        cwk_path_get_dirname(m_string_get_cstr(dir), &length);
        m_string_left(dir, length);
        gui_file_listing_absolute(m_string_get_cstr(dir), dir);
    } else if(type != SDL_PATHTYPE_DIRECTORY) {
        const bool has_current = current != NULL && current[0] != '\0';
        gui_file_listing_absolute(has_current ? current : ".", dir);
    }
    m_string_swap(listing->dir, dir);
    m_string_clear(dir);

    gui_file_entry_array_t entries;
    gui_file_entry_array_init(entries);
    if(SDL_EnumerateDirectory(m_string_get_cstr(listing->dir), gui_file_listing_add, entries)) {
        if(gui_file_entry_array_size(entries) > 1) {
            qsort(
                gui_file_entry_array_get(entries, 0),
                gui_file_entry_array_size(entries),
                sizeof(gui_file_entry_t),
                gui_file_listing_cmp);
        }
        gui_file_entry_array_swap(listing->entries, entries);
    } else {
        listing->error = true;
    }
    gui_file_entry_array_clear(entries);

#if PLAT_OS == PLAT_OS_WINDOWS
    for(char letter = 'A'; letter <= 'Z'; letter++) {
        char drive[] = {letter, ':', '\\', '\0'};
        if(gui_file_listing_path_type(drive) != SDL_PATHTYPE_NONE) {
            m_string_set_cstr(*m_string_list_push_back_new(listing->drives), drive);
        }
    }
#endif
}

bool gui_file_picker_filter_match(const char* name, const char* filter) {
    return filter[0] == '\0' || SDL_strcasestr(name, filter) != NULL;
}

typedef struct {
    gui_file_picker_t* picker;
    m_string_t requested;
    m_string_t current;
    // Going somewhere else rather than refreshing
    bool go;
    gui_file_listing_t listing;
} gui_file_picker_job_t;

static void gui_file_picker_job_work(job_t* job, void* ctx) {
    UNUSED(job);
    gui_file_picker_job_t* load = ctx;
    gui_file_listing_load(
        &load->listing,
        m_string_get_cstr(load->requested),
        m_string_get_cstr(load->current));
}

static void gui_file_picker_job_done(void* ctx, bool cancelled) {
    gui_file_picker_job_t* load = ctx;
    if(!cancelled) {
        gui_file_picker_t* picker = load->picker;
        picker->job = NULL;
        const bool moved = !m_string_equal_p(picker->listing.dir, load->listing.dir);
        if(load->go || moved) {
            m_string_reset(picker->filter);
            m_string_reset(picker->selected);
            m_string_set(picker->location, load->listing.dir);
        }
        gui_file_listing_t old = picker->listing;
        picker->listing = load->listing;
        load->listing = old;

        // Kept selected while it still exists
        bool found = false;
        for each(gui_file_entry_t*, entry, gui_file_entry_array_t, picker->listing.entries) {
            if(m_string_equal_p((*entry)->name, picker->selected)) {
                found = true;
                break;
            }
        }
        if(!found) {
            m_string_reset(picker->selected);
        }
    }
    m_string_clear(load->requested);
    m_string_clear(load->current);
    gui_file_listing_clear(&load->listing);
    free(load);
}

void gui_file_picker_load(gui_file_picker_t* picker, const char* requested, bool go) {
    if(picker->job != NULL) {
        job_cancel(picker->job);
    }
    gui_file_picker_job_t* load = malloc(sizeof(gui_file_picker_job_t));
    load->picker = picker;
    m_string_init_set(load->requested, requested);
    m_string_init_set(load->current, picker->listing.dir);
    load->go = go;
    gui_file_listing_init(&load->listing);
    picker->elapsed = 0.0f;
    picker->job = jobs_submit(
        picker->gui->app->jobs,
        gui_file_picker_job_work,
        gui_file_picker_job_done,
        load);
}

static void gui_file_picker_go_into(gui_file_picker_t* picker, const char* name) {
    char buf[4096];
    const size_t size = cwk_path_join(
        m_string_get_cstr(picker->listing.dir),
        name,
        buf,
        sizeof(buf));
    if(size < sizeof(buf)) {
        gui_file_picker_load(picker, buf, true);
    }
}

// Closes the picker, path is NULL when cancelled or for buttons
static bool gui_file_picker_report(gui_file_picker_t* picker, const char* path, int32_t button) {
    if(!picker->reported) {
        picker->reported = true;
        if(picker->callback != NULL) {
            picker->callback(picker->gui, path, button, picker->ctx);
        }
    }
    return true;
}

static bool gui_file_picker_report_entry(gui_file_picker_t* picker, const char* name) {
    m_string_t path;
    m_string_init_set(path, picker->listing.dir);
    if(name != NULL) {
        char buf[4096];
        const size_t size = cwk_path_join(m_string_get_cstr(path), name, buf, sizeof(buf));
        if(size < sizeof(buf)) {
            m_string_set_cstr(path, buf);
        }
    }
    gui_file_picker_report(picker, m_string_get_cstr(path), -1);
    m_string_clear(path);
    return true;
}

static void gui_file_picker_location(gui_t* gui, gui_file_picker_t* picker) {
    ImGui_SetNextItemWidth(gui->io->DisplaySize.x * 0.7f);
    bool go = gui_ui_input_text(
        gui,
        "###location_bar",
        NULL,
        picker->location,
        ImGuiInputTextFlags_EnterReturnsTrue);
    if(ImGui_BeginPopupContextItemEx("###location_context", ImGuiPopupFlags_MouseButtonRight)) {
        if(ImGui_Selectable(mdi_content_copy " Copy")) {
            ImGui_SetClipboardText(m_string_get_cstr(picker->location));
        }
        if(ImGui_Selectable(mdi_content_paste " Paste")) {
            const char* clipboard = ImGui_GetClipboardText();
            if(clipboard != NULL && clipboard[0] != '\0') {
                m_string_set_cstr(picker->location, clipboard);
                go = true;
            }
        }
        ImGui_EndPopup();
    }
    if(go) {
        gui_file_picker_load(picker, m_string_get_cstr(picker->location), true);
    }
}

static void gui_file_picker_drives(gui_t* gui, gui_file_picker_t* picker) {
    const m_string_list_ptr drives = picker->listing.drives;
    if(m_string_list_empty_p(drives)) return;
    const char* current = "";
    for each(m_string_t*, drive, m_string_list_t, drives) {
        if(m_string_start_with_string_p(picker->listing.dir, *drive)) {
            current = m_string_get_cstr(*drive);
        }
    }
    ImGui_SameLine();
    ImGui_SetNextItemWidth(ImGui_GetFontSize() * 4);
    if(ImGui_BeginCombo("###drive_selector", current, ImGuiComboFlags_None)) {
        for each(m_string_t*, drive, m_string_list_t, drives) {
            const bool selected = strcmp(current, m_string_get_cstr(*drive)) == 0;
            if(ImGui_SelectableEx(m_string_get_cstr(*drive), selected, 0, (ImVec2){0, 0})) {
                gui_file_picker_load(picker, m_string_get_cstr(*drive), true);
            }
        }
        ImGui_EndCombo();
    }
    UNUSED(gui);
}

// True if the picker should close
static bool gui_file_picker_list(gui_t* gui, gui_file_picker_t* picker, float32_t width) {
    bool close = false;
    const char* filter = m_string_get_cstr(picker->filter);
    ImGui_PushStyleColor4(ImGuiCol_Header, gui->style->Colors[ImGuiCol_ButtonHovered]);
    if(ImGui_BeginListBox("###file_list", (ImVec2){width, gui->io->DisplaySize.y * 0.65f})) {
        size_t shown = 0;
        m_string_t label;
        m_string_init(label);
        for each(gui_file_entry_t*, entry, gui_file_entry_array_t, picker->listing.entries) {
            const char* name = m_string_get_cstr((*entry)->name);
            if(!gui_file_picker_filter_match(name, filter)) continue;
            shown++;
            if(!ImGui_IsRectVisibleBySize((ImVec2){1.0f, ImGui_GetTextLineHeight()})) {
                ImGui_Dummy((ImVec2){0.0f, ImGui_GetTextLineHeight()});
                continue;
            }
            m_string_printf(
                label,
                "%s  %s###%s",
                (*entry)->dir ? mdi_folder_outline : mdi_file_outline,
                name,
                name);
            const bool selected = m_string_equal_p((*entry)->name, picker->selected);
            if(ImGui_SelectableEx(m_string_get_cstr(label), selected, 0, (ImVec2){0, 0})) {
                m_string_set(picker->selected, (*entry)->name);
            }
            if(ImGui_IsItemHovered(ImGuiHoveredFlags_None) &&
               ImGui_IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if((*entry)->dir) {
                    gui_file_picker_go_into(picker, name);
                    break;
                } else if(!picker->dir_picker) {
                    close = gui_file_picker_report_entry(picker, name);
                    break;
                }
            }
        }
        m_string_clear(label);
        if(shown == 0 && picker->job == NULL) {
            ImGui_TextDisabled(
                "%s",
                picker->listing.error ? "Cannot open this folder!" :
                filter[0] != '\0'     ? "No items match your filter!" :
                                        "This folder is empty!");
        }
        ImGui_EndListBox();
    }
    ImGui_PopStyleColor();
    return close;
}

static const gui_file_entry_t* gui_file_picker_selected(gui_file_picker_t* picker) {
    if(m_string_empty_p(picker->selected)) return NULL;
    for each(gui_file_entry_t*, entry, gui_file_entry_array_t, picker->listing.entries) {
        if(m_string_equal_p((*entry)->name, picker->selected)) return entry;
    }
    return NULL;
}

// Cut short so the filter bar stays next to it, in line with the list
static void gui_file_picker_selected_text(gui_t* gui, const char* text, float32_t space) {
    const float32_t width = space - gui->style->ItemSpacing.x;
    if(width <= 0.0f) {
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
        return;
    }
    const ImVec2 pos = ImGui_GetCursorScreenPos();
    // Lowered to the baseline of the buttons, like text on its own
    const float32_t baseline = ImGui_GetCurrentWindowRead()->DC.CurrLineTextBaseOffset;
    const float32_t line = ImGui_GetTextLineHeight();
    ImGui_Dummy((ImVec2){width, baseline + line});
    ImGui_RenderTextEllipsis(
        ImGui_GetWindowDrawList(),
        (ImVec2){pos.x, pos.y + baseline},
        (ImVec2){pos.x + width, pos.y + baseline + line},
        pos.x + width,
        text,
        NULL,
        NULL);
    if(ImGui_CalcTextSize(text).x > width) {
        ImGui_SetItemTooltip("%s", text);
    }
}

static bool gui_file_picker_content(gui_t* gui, void* ctx) {
    gui_file_picker_t* picker = ctx;
    if(!m_string_empty_p(picker->dropped)) {
        return gui_file_picker_report(picker, m_string_get_cstr(picker->dropped), -1);
    }
    if(gui_ui_should_close_weak_modal(gui)) {
        return gui_file_picker_report(picker, NULL, -1);
    }

    picker->elapsed += gui->io->DeltaTime;
    if(picker->elapsed > GUI_FILE_PICKER_REFRESH_INTERVAL && picker->job == NULL) {
        gui_file_picker_load(picker, m_string_get_cstr(picker->listing.dir), false);
    }

    ImGui_BeginGroup();
    if(ImGui_Button(mdi_arrow_up)) {
        gui_file_picker_go_into(picker, "..");
    }
    gui_file_picker_drives(gui, picker);
    ImGui_SameLine();
    gui_file_picker_location(gui, picker);
    ImGui_SameLine();
    if(ImGui_Button(mdi_refresh)) {
        gui_file_picker_load(picker, m_string_get_cstr(picker->listing.dir), false);
    }
    ImGui_EndGroup();
    const float32_t width = ImGui_GetItemRectSize().x;
    const float32_t start_x = ImGui_GetItemRectMin().x - ImGui_GetWindowPos().x;

    if(gui_file_picker_list(gui, picker, width)) return true;

    const gui_file_entry_t* selected = gui_file_picker_selected(picker);
    const bool is_dir = selected == NULL || (*selected)->dir;
    const bool can_pick = picker->dir_picker ? is_dir : !is_dir;

    if(ImGui_Button(mdi_cancel " Cancel")) {
        return gui_file_picker_report(picker, NULL, -1);
    }
    int32_t i = 0;
    for each(m_string_t*, button, m_string_list_t, picker->buttons) {
        ImGui_SameLine();
        if(ImGui_Button(m_string_get_cstr(*button))) {
            return gui_file_picker_report(picker, NULL, i);
        }
        i++;
    }

    ImGui_SameLine();
    ImGui_BeginDisabled(selected == NULL || !(*selected)->dir);
    if(ImGui_Button(mdi_folder_open_outline " Open")) {
        gui_file_picker_go_into(picker, m_string_get_cstr((*selected)->name));
    }
    ImGui_EndDisabled();
    ImGui_SameLine();
    ImGui_BeginDisabled(!can_pick);
    const bool ok = ImGui_Button(mdi_check " Ok");
    ImGui_EndDisabled();
    if(ok) {
        return gui_file_picker_report_entry(
            picker,
            selected != NULL ? m_string_get_cstr((*selected)->name) : NULL);
    }

    // The selected text gets at least a quarter of the list and the filter bar at most a quarter,
    // both share a line below the buttons when that leaves too little for the filter bar. Python
    // placed it half a list after the buttons, which went past the list.
    const float32_t end_x = start_x + width;
    ImGui_SameLine();
    float32_t filter_width = MIN(width * 0.25f, end_x - ImGui_GetCursorPosX() - width * 0.25f);
    if(filter_width < gui_ui_size(gui, 100.0f)) {
        ImGui_NewLine();
        filter_width = width * 0.5f;
    }
    const float32_t selected_x = ImGui_GetCursorPosX();
    const float32_t filter_x = end_x - filter_width;
    if(can_pick) {
        m_string_t text;
        const char* name = selected != NULL ? m_string_get_cstr((*selected)->name) : NULL;
        if(name == NULL) {
            const char* dir = m_string_get_cstr(picker->listing.dir);
            size_t length;
            cwk_path_get_basename(dir, &name, &length);
            m_string_init_printf(text, "Selected:  %.*s", (int)length, name != NULL ? name : dir);
        } else {
            m_string_init_printf(text, "Selected:  %s", name);
        }
        gui_file_picker_selected_text(gui, m_string_get_cstr(text), filter_x - selected_x);
        m_string_clear(text);
    } else {
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
    }

    ImGui_SameLine();
    ImGui_SetCursorPosX(filter_x);
    if(gui_ui_is_topmost(gui) && !ImGui_IsAnyItemActive()) {
        gui_ui_capture_typing(gui, picker->filter);
    }
    ImGui_SetNextItemWidth(filter_width);
    gui_ui_input_text(gui, "###filter_bar", "Filter...", picker->filter, ImGuiInputTextFlags_None);
    if(ImGui_BeginPopupContextItemEx("###filter_context", ImGuiPopupFlags_MouseButtonRight)) {
        gui_ui_text_context_ex(gui, picker->filter, true, false);
        ImGui_EndPopup();
    }
    return false;
}

static void gui_file_picker_free(void* ctx) {
    gui_file_picker_t* picker = ctx;
    if(picker->gui->ui_state.file_picker == picker) {
        picker->gui->ui_state.file_picker = NULL;
    }
    if(picker->job != NULL) {
        job_cancel(picker->job);
    }
    if(picker->ctx_free != NULL) {
        picker->ctx_free(picker->ctx);
    }
    m_string_list_clear(picker->buttons);
    gui_file_listing_clear(&picker->listing);
    m_string_clear(picker->location);
    m_string_clear(picker->filter);
    m_string_clear(picker->selected);
    m_string_clear(picker->dropped);
    free(picker);
}

void gui_ui_file_picker_open(gui_t* gui, const gui_file_picker_params_t* params) {
    gui_file_picker_t* picker = malloc(sizeof(gui_file_picker_t));
    picker->gui = gui;
    picker->dir_picker = params->dir;
    picker->callback = params->callback;
    picker->ctx = params->ctx;
    picker->ctx_free = params->ctx_free;
    m_string_list_init(picker->buttons);
    for(size_t i = 0; i < params->buttons_count; i++) {
        m_string_set_cstr(*m_string_list_push_back_new(picker->buttons), params->buttons[i]);
    }
    gui_file_listing_init(&picker->listing);
    m_string_init(picker->location);
    m_string_init(picker->filter);
    m_string_init(picker->selected);
    m_string_init(picker->dropped);
    picker->job = NULL;
    picker->elapsed = 0.0f;
    picker->reported = false;
    gui_file_picker_load(picker, params->start_dir != NULL ? params->start_dir : "", true);

    // Closing with escape or by clicking outside is handled by the picker to report it
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = params->title,
            .id = "file_picker",
            .content = gui_file_picker_content,
            .ctx = picker,
            .ctx_free = gui_file_picker_free,
        });
    gui->ui_state.file_picker = picker;
}

bool gui_ui_file_picker_drop(gui_t* gui, const char* path) {
    gui_file_picker_t* picker = gui->ui_state.file_picker;
    if(picker == NULL || gui_popup_ptr_list_empty_p(gui->ui_state.popups)) return false;
    // Only when it's on top, like Python
    const gui_popup_t* top = *gui_popup_ptr_list_back(gui->ui_state.popups);
    if(top->ctx != picker || top->closed) return false;
    const SDL_PathType type = gui_file_listing_path_type(path);
    if(type != (picker->dir_picker ? SDL_PATHTYPE_DIRECTORY : SDL_PATHTYPE_FILE)) return false;
    m_string_set_cstr(picker->dropped, path);
    return true;
}
