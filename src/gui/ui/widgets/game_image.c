#include "../_ui.h"
#include "gui/images.h"

bool gui_ui_image_visible(
    ImVec2* min,
    ImVec2* max,
    ImVec2* uv_min,
    ImVec2* uv_max,
    ImDrawFlags* flags,
    float32_t loaded) {
    const ImVec2 uv_size = {uv_max->x - uv_min->x, uv_max->y - uv_min->y};
    if(uv_size.x <= 0.0f || uv_size.y <= 0.0f) return false;
    const ImVec2 visible_min = {MAX(uv_min->x, 0.0f), MAX(uv_min->y, 0.0f)};
    const ImVec2 visible_max = {MIN(uv_max->x, 1.0f), MIN(uv_max->y, MIN(loaded, 1.0f))};
    if(visible_min.x >= visible_max.x || visible_min.y >= visible_max.y) return false;

    const bool left = visible_min.x == uv_min->x;
    const bool top = visible_min.y == uv_min->y;
    const bool right = visible_max.x == uv_max->x;
    const bool bottom = visible_max.y == uv_max->y;
    ImDrawFlags corners = ImDrawFlags_RoundCornersNone;
    if(top && left) corners |= ImDrawFlags_RoundCornersTopLeft;
    if(top && right) corners |= ImDrawFlags_RoundCornersTopRight;
    if(bottom && left) corners |= ImDrawFlags_RoundCornersBottomLeft;
    if(bottom && right) corners |= ImDrawFlags_RoundCornersBottomRight;
    // No corner bits means all corners to ImGui
    *flags &= corners;
    if(*flags == ImDrawFlags_None) *flags = ImDrawFlags_RoundCornersNone;

    const ImVec2 size = {max->x - min->x, max->y - min->y};
    const ImVec2 out_min = {
        min->x + (visible_min.x - uv_min->x) / uv_size.x * size.x,
        min->y + (visible_min.y - uv_min->y) / uv_size.y * size.y,
    };
    const ImVec2 out_max = {
        min->x + (visible_max.x - uv_min->x) / uv_size.x * size.x,
        min->y + (visible_max.y - uv_min->y) / uv_size.y * size.y,
    };
    *min = out_min;
    *max = out_max;
    *uv_min = visible_min;
    *uv_max = visible_max;
    return true;
}

void gui_ui_image_zoom_wheel(gui_t* gui, float32_t wheel, bool shift, bool alt) {
    settings_t* settings = gui->app->settings;
    const float32_t diff = wheel * 3.0f;
    if(diff == 0.0f) return;
    if(alt) {
        gui->ui_state.zoom_area_wheel += diff;
        const int32_t steps = (int32_t)gui->ui_state.zoom_area_wheel;
        if(steps == 0) return;
        gui->ui_state.zoom_area_wheel -= (float32_t)steps;
        settings->zoom_area = CLAMP(settings->zoom_area + steps, 1, 500);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_zoom_area);
    } else if(shift) {
        settings->zoom_times = CLAMP(settings->zoom_times * (diff / 50.0f + 1.0f), 1.0f, 20.0f);
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_zoom_times);
    }
}

void gui_ui_image_crop(
    ImVec2 image,
    ImVec2 out,
    bool fit,
    ImVec2* min,
    ImVec2* max,
    ImVec2* uv_min,
    ImVec2* uv_max) {
    *uv_min = (ImVec2){0.0f, 0.0f};
    *uv_max = (ImVec2){1.0f, 1.0f};
    const float32_t ratio = out.x / out.y;
    const float32_t image_ratio = image.x / image.y;
    // Python's crop_to_ratio(), but fitting shrinks the rect instead of going past the uvs, which
    // would repeat the edge pixels without a border color
    if(fit && image_ratio >= ratio) {
        const float32_t height = out.x / image_ratio;
        min->y += (out.y - height) / 2.0f;
        max->y = min->y + height;
    } else if(fit) {
        const float32_t width = out.y * image_ratio;
        min->x += (out.x - width) / 2.0f;
        max->x = min->x + width;
    } else if(image_ratio >= ratio) {
        const float32_t crop = (1.0f - ratio / image_ratio) / 2.0f;
        uv_min->x = crop;
        uv_max->x = 1.0f - crop;
    } else {
        const float32_t crop = (1.0f - image_ratio / ratio) / 2.0f;
        uv_min->y = crop;
        uv_max->y = 1.0f - crop;
    }
}

void gui_ui_image_error(gui_t* gui, const char* text, const char* hover_text, ImVec2 size) {
    m_string_t full;
    m_string_init(full);
    ImVec2 text_size = ImGui_CalcTextSize(text);
    if(text_size.x >= size.x) {
        m_string_printf(full, "%s\n%s", text, hover_text);
        hover_text = m_string_get_cstr(full);
        text = "( ! )";
        text_size = ImGui_CalcTextSize(text);
    }
    const ImVec2 pos = ImGui_GetCursorPos();
    ImGui_SetCursorPos(
        (ImVec2){pos.x + (size.x - text_size.x) / 2.0f, pos.y + (size.y - text_size.y) / 2.0f});
    gui_ui_hover_text(gui, hover_text, text, false);
    m_string_clear(full);
    ImGui_SetCursorPos(pos);
}

// Like Python's draw_game_image_error()
static void gui_ui_game_image_error(
    gui_t* gui,
    game_t* game,
    gui_image_status_t status,
    const char* error,
    ImVec2 size) {
    const char* text;
    const char* hover_text;
    if(status == GUI_IMAGE_MISSING) {
        text = "Image missing!";
        if(game->custom) {
            hover_text = "Right click in More Info popup to add an image.";
        } else if(m_string_equal_cstr_p(game->image_url, "blocked")) {
            hover_text = "This image link blocks us! You can blame Imgur.";
        } else if(m_string_equal_cstr_p(game->image_url, "missing")) {
            hover_text = "This thread does not seem to have an image!";
        } else if(m_string_equal_cstr_p(game->image_url, "dead")) {
            hover_text = "This image link cannot be reached anymore!";
        } else {
            hover_text = "Run a refresh/recheck to try downloading it again!";
        }
    } else {
        text = "Image error!";
        hover_text = error[0] != '\0' ? error : "Unknown error";
    }
    gui_ui_image_error(gui, text, hover_text, size);
}

void gui_ui_image_placeholder(ImVec2 size, float32_t rounding, ImDrawFlags flags) {
    const ImVec2 min = ImGui_GetCursorScreenPos();
    ImDrawList_AddRectFilledEx(
        ImGui_GetWindowDrawList(),
        min,
        (ImVec2){min.x + size.x, min.y + size.y},
        ImGui_GetColorU32(ImGuiCol_FrameBg),
        rounding,
        flags);
    const ImVec2 icon_size = ImGui_CalcTextSize(mdi_image_outline);
    const ImVec2 pos = ImGui_GetCursorPos();
    ImGui_SetCursorPos(
        (ImVec2){pos.x + (size.x - icon_size.x) / 2.0f, pos.y + (size.y - icon_size.y) / 2.0f});
    ImGui_TextDisabled(mdi_image_outline);
    ImGui_SetCursorPos(pos);
}

bool gui_ui_image_near(gui_t* gui, ImVec2 size) {
    if(!gui->app->settings->preload_nearby_images) return ImGui_IsRectVisibleBySize(size);
    // Up to a screen away, so they are ready once scrolled to
    const ImVec2 pos = ImGui_GetCursorScreenPos();
    const ImVec2 display = gui->io->DisplaySize;
    return ImGui_IsRectVisible(
        (ImVec2){pos.x - display.x, pos.y - display.y},
        (ImVec2){pos.x + size.x + display.x, pos.y + size.y + display.y});
}

bool gui_ui_game_image(
    gui_t* gui,
    game_t* game,
    ImVec2 size,
    float32_t rounding,
    ImDrawFlags flags) {
    const bool visible = gui_ui_image_near(gui, size);
    if(visible) {
        const char* error;
        const gui_image_status_t status = gui_images_use(gui, game->id, &error);
        ImVec2 image_size;
        float32_t loaded;
        SDL_GPUTexture* texture = gui_images_texture(gui, game->id, &image_size, &loaded);
        if(texture != NULL) {
            ImVec2 min = ImGui_GetCursorScreenPos();
            ImVec2 max = {min.x + size.x, min.y + size.y};
            ImVec2 uv_min;
            ImVec2 uv_max;
            gui_ui_image_crop(
                image_size,
                size,
                gui->app->settings->fit_images,
                &min,
                &max,
                &uv_min,
                &uv_max);
            // Filled in from the top while it's uploaded
            if(loaded < 1.0f) {
                gui_ui_image_placeholder(size, rounding, flags);
            }
            ImDrawFlags image_flags = flags;
            if(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &image_flags, loaded)) {
                ImDrawList_AddImageRounded(
                    ImGui_GetWindowDrawList(),
                    (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)texture},
                    min,
                    max,
                    uv_min,
                    uv_max,
                    IM_COL32_WHITE,
                    rounding,
                    image_flags);
            }
        } else if(status == GUI_IMAGE_MISSING || status == GUI_IMAGE_ERROR) {
            gui_ui_game_image_error(gui, game, status, error, size);
        } else {
            gui_ui_image_placeholder(size, rounding, flags);
        }
    }
    ImGui_Dummy(size);
    return visible;
}

bool gui_ui_game_image_size(gui_t* gui, game_t* game, ImVec2* size) {
    if(gui_images_use(gui, game->id, NULL) != GUI_IMAGE_READY) return false;
    return gui_images_texture(gui, game->id, size, NULL) != NULL;
}
