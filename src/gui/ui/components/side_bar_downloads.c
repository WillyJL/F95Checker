#include "_side_bar.h"

#include "downloads/downloads.h"

static const char* const gui_ui_side_bar_download_states[] = {
    [APP_DOWNLOAD_PREPARING] = "Preparing",
    [APP_DOWNLOAD_DOWNLOADING] = "Downloading",
    [APP_DOWNLOAD_VERIFYING] = "Verifying",
    [APP_DOWNLOAD_EXTRACTING] = "Extracting",
    [APP_DOWNLOAD_STOPPED] = "Stopped",
    [APP_DOWNLOAD_DELETING] = "Deleting",
};

static float32_t gui_ui_side_bar_download_button_width(gui_t* gui, const char* icon) {
    return ImGui_CalcTextSize(icon).x + 2.0f * gui->style->FramePadding.x +
           gui->style->ItemSpacing.x;
}

static bool gui_ui_side_bar_download_stepping(const app_download_t* download) {
    return download->state == APP_DOWNLOAD_VERIFYING || download->state == APP_DOWNLOAD_EXTRACTING;
}

static void gui_ui_side_bar_download_text(
    gui_t* gui,
    const app_download_t* download,
    bool failed,
    m_string_ptr out) {
    if(download->state == APP_DOWNLOAD_DOWNLOADING) {
        m_string_t size, speed;
        m_string_init(size);
        m_string_init(speed);
        downloads_size_format((float64_t)download->progress, true, size);
        downloads_size_format(app_download_speed(download), false, speed);
        m_string_printf(
            out,
            "%7s %2d%% (%7s/s)",
            m_string_get_cstr(size),
            gui_ui_percent(download->progress, download->total),
            m_string_get_cstr(speed));
        m_string_clear(size);
        m_string_clear(speed);
    } else if(download->state == APP_DOWNLOAD_STOPPED) {
        m_string_set_cstr(out, failed ? "Error!" : "Done!");
    } else if(gui_ui_side_bar_download_stepping(download) && download->step_total > 0) {
        m_string_printf(
            out,
            "%s... %2d%%",
            gui_ui_side_bar_download_states[download->state],
            gui_ui_percent((int64_t)download->step_progress, (int64_t)download->step_total));
    } else {
        m_string_printf(out, "%s...", gui_ui_side_bar_download_states[download->state]);
    }
    UNUSED(gui);
}

// Returns false once it's gone
static bool gui_ui_side_bar_download(gui_t* gui, app_download_t* download) {
    app_t* app = gui->app;
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted(m_string_get_cstr(download->name));
    const bool failed = app_download_failed(download);

    float32_t space_after = 0.0f;
    if(download->state == APP_DOWNLOAD_DOWNLOADING) {
        space_after = gui_ui_side_bar_download_button_width(gui, mdi_stop);
    } else if(download->state == APP_DOWNLOAD_STOPPED) {
        if(ImGui_Button(mdi_folder_open_outline)) {
            app_download_open(app, download, true);
        }
        ImGui_SameLine();
        if(!failed) {
            if(ImGui_Button(mdi_open_in_app)) {
                app_download_open(app, download, false);
            }
        } else if(ImGui_Button(mdi_refresh)) {
            app_download_retry(app, download);
        }
        ImGui_SameLine();
        space_after = gui_ui_side_bar_download_button_width(gui, mdi_cancel) +
                      gui_ui_side_bar_download_button_width(gui, mdi_trash_can_outline);
    }

    const bool downloading = download->state == APP_DOWNLOAD_DOWNLOADING;
    float32_t ratio = 0.0f;
    if(gui_ui_side_bar_download_stepping(download)) {
        ratio = (float32_t)download->step_progress /
                (float32_t)(download->step_total > 0 ? download->step_total : 1);
    } else if(!failed || downloading) {
        ratio = (float32_t)download->progress /
                (float32_t)(download->total > 0 ? download->total : 1);
    }
    const float32_t width = ImGui_GetContentRegionAvail().x - space_after;
    const float32_t height = ImGui_GetFrameHeight();
    ImGui_ProgressBar(ratio, (ImVec2){width, height}, "");
    const ImVec2 bar_min = ImGui_GetItemRectMin();
    if(download->state == APP_DOWNLOAD_STOPPED && failed) {
        m_string_t error;
        if(!m_string_empty_p(download->error)) {
            m_string_init_set(error, download->error);
        } else {
            m_string_init_printf(
                error,
                "Received less data than expected (%lld != %lld)",
                (long long)download->progress,
                (long long)download->total);
        }
        gui_ui_hover_text(gui, m_string_get_cstr(error), NULL, false);
        m_string_clear(error);
    }

    m_string_t text;
    m_string_init(text);
    gui_ui_side_bar_download_text(gui, download, failed, text);
    ImGui_PushFontFloat(gui->fonts.mono, 15.0f);
    const ImVec2 text_size = ImGui_CalcTextSize(m_string_get_cstr(text));
    ImDrawList_AddText(
        ImGui_GetWindowDrawList(),
        (ImVec2){
            bar_min.x + (width - text_size.x) / 2.0f,
            bar_min.y + (height - text_size.y) / 2.0f},
        ImGui_GetColorU32ImVec4((ImVec4){1.0f, 1.0f, 1.0f, 1.0f}),
        m_string_get_cstr(text));
    ImGui_PopFont();
    m_string_clear(text);

    if(downloading) {
        ImGui_SameLine();
        ImGui_BeginDisabled(download->cancel);
        if(ImGui_Button(mdi_stop)) {
            app_download_stop(app, download);
        }
        ImGui_EndDisabled();
    } else if(download->state == APP_DOWNLOAD_STOPPED) {
        ImGui_SameLine();
        if(ImGui_Button(mdi_cancel)) {
            app_download_remove(app, download);
            return false;
        }
        ImGui_SameLine();
        if(ImGui_Button(mdi_trash_can_outline)) {
            app_download_delete(app, download);
        }
    }
    return true;
}

void gui_ui_side_bar_downloads(gui_t* gui) {
    app_download_ptr_array_t* downloads = &gui->app->downloads;
    if(app_download_ptr_array_empty_p(*downloads)) return;
    ImGui_TextUnformatted("\nDonor DDL:\n");
    for(size_t i = 0; i < app_download_ptr_array_size(*downloads);) {
        app_download_t* download = *app_download_ptr_array_get(*downloads, i);
        ImGui_PushIDPtr(download);
        const bool kept = gui_ui_side_bar_download(gui, download);
        ImGui_PopID();
        if(kept) i++;
    }
}
