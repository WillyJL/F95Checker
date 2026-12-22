#include "../_ui.h"
#include "gui/images.h"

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

static void gui_ui_game_image_placeholder(ImVec2 size, float32_t rounding, ImDrawFlags flags) {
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

bool gui_ui_game_image(
    gui_t* gui,
    game_t* game,
    ImVec2 size,
    float32_t rounding,
    ImDrawFlags flags) {
    bool visible;
    if(gui->app->settings->preload_nearby_images) {
        // Up to a screen away, so they are ready once scrolled to
        const ImVec2 pos = ImGui_GetCursorScreenPos();
        const ImVec2 display = gui->io->DisplaySize;
        visible = ImGui_IsRectVisible(
            (ImVec2){pos.x - display.x, pos.y - display.y},
            (ImVec2){pos.x + size.x + display.x, pos.y + size.y + display.y});
    } else {
        visible = ImGui_IsRectVisibleBySize(size);
    }
    if(visible) {
        const char* error;
        const gui_image_status_t status = gui_images_use(gui, game->id, &error);
        ImVec2 image_size;
        SDL_GPUTexture* texture = gui_images_texture(gui, game->id, &image_size);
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
            ImDrawList_AddImageRounded(
                ImGui_GetWindowDrawList(),
                (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)texture},
                min,
                max,
                uv_min,
                uv_max,
                IM_COL32_WHITE,
                rounding,
                flags);
        } else if(status == GUI_IMAGE_MISSING || status == GUI_IMAGE_ERROR) {
            gui_ui_game_image_error(gui, game, status, error, size);
        } else {
            gui_ui_game_image_placeholder(size, rounding, flags);
        }
    }
    ImGui_Dummy(size);
    return visible;
}

bool gui_ui_game_image_size(gui_t* gui, game_t* game, ImVec2* size) {
    if(gui_images_use(gui, game->id, NULL) != GUI_IMAGE_READY) return false;
    return gui_images_texture(gui, game->id, size) != NULL;
}
