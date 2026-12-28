#include "_side_bar.h"
#include "gui/images.h"

// Caches and what's compressed change with these, which apply to images loaded from then on
static void gui_ui_side_bar_compress_changed(gui_t* gui) {
    gui_images_reload_all(gui);
    app_images_compress_all(gui->app);
}

static void gui_ui_side_bar_tex_compress(gui_t* gui) {
    static const char* names[] = {
        [TEX_COMPRESS_DISABLED] = "Disabled",
        [TEX_COMPRESS_ASTC] = "ASTC",
        [TEX_COMPRESS_BC7] = "BC7",
    };
    settings_t* settings = gui->app->settings;
    int32_t current = settings->tex_compress - TEX_COMPRESS_DISABLED;
    if(ImGui_ComboChar("###tex_compress", &current, &names[TEX_COMPRESS_DISABLED], 3)) {
        settings->tex_compress = (tex_compress_t)(current + TEX_COMPRESS_DISABLED);
        // Animations can't stay compressed as textures without them
        if(settings->tex_compress == TEX_COMPRESS_DISABLED) {
            if(settings->anim_compress_covers == ANIM_COMPRESS_TEXTURE) {
                settings->anim_compress_covers = ANIM_COMPRESS_AV1;
                app_setting_changed(gui->app, DB_SETTINGS_COLUMN_anim_compress_covers);
            }
            if(settings->anim_compress_previews == ANIM_COMPRESS_TEXTURE) {
                settings->anim_compress_previews = ANIM_COMPRESS_AV1;
                app_setting_changed(gui->app, DB_SETTINGS_COLUMN_anim_compress_previews);
            }
        }
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_tex_compress);
        gui_ui_side_bar_compress_changed(gui);
    }
}

// Texture can only be picked while texture compression is enabled
static void gui_ui_side_bar_anim_compress(
    gui_t* gui,
    const char* id,
    anim_compress_t* value,
    db_settings_column_t column) {
    static const char* names[] = {
        [ANIM_COMPRESS_DISABLED] = "Original",
        [ANIM_COMPRESS_AV1] = "AV1",
        [ANIM_COMPRESS_TEXTURE] = "Texture",
    };
    const bool tex = gui->app->settings->tex_compress != TEX_COMPRESS_DISABLED;
    ImGui_SetNextItemWidth(-FLT_MIN);
    if(!ImGui_BeginCombo(id, names[*value], 0)) return;
    for(anim_compress_t i = ANIM_COMPRESS_DISABLED; i <= ANIM_COMPRESS_TEXTURE; i++) {
        const bool disabled = i == ANIM_COMPRESS_TEXTURE && !tex;
        const bool selected = *value == i;
        if(ImGui_SelectableEx(
               names[i],
               selected,
               disabled ? ImGuiSelectableFlags_Disabled : 0,
               (ImVec2){0, 0}) &&
           !selected) {
            *value = i;
            app_setting_changed(gui->app, column);
            gui_ui_side_bar_compress_changed(gui);
        }
        if(selected) {
            ImGui_SetItemDefaultFocus();
        }
    }
    ImGui_EndCombo();
}

// Shown as original while texture compression is disabled, as it is then
static void gui_ui_side_bar_tex_compress_target(
    gui_t* gui,
    const char* id,
    bool* value,
    db_settings_column_t column) {
    static const char* names[] = {"Original", "Texture"};
    const bool tex = gui->app->settings->tex_compress != TEX_COMPRESS_DISABLED;
    int32_t current = tex && *value;
    ImGui_BeginDisabled(!tex);
    ImGui_SetNextItemWidth(-FLT_MIN);
    if(ImGui_ComboChar(id, &current, names, ARRAY_LEN(names))) {
        *value = current;
        app_setting_changed(gui->app, column);
        gui_ui_side_bar_compress_changed(gui);
    }
    ImGui_EndDisabled();
}

#define SIDE_BAR_COMPRESS_TOOLTIP                                                                   \
    "How images are compressed, separately for covers and preview images, and for still and "       \
    "animated ones.\n"                                                                              \
    "\n"                                                                                            \
    "Original:\n"                                                                                   \
    "Images are kept as they are downloaded.\n"                                                     \
    "AV1:\n"                                                                                        \
    "Animations are converted to AVIF with AV1 and the originals are removed. They take several "   \
    "times less disk space and load faster than GIFs, with little loss in visual quality. This is " \
    "the default for animations.\n"                                                                 \
    "Texture:\n"                                                                                    \
    "Images are compressed in the Tex compress format, so they load much faster and take less "     \
    "VRAM, at the cost of more disk space for the compressed copies. Only available while Tex "     \
    "compress is enabled.\n"                                                                        \
    "\n"                                                                                            \
    "Animations already converted to AVIF stay that way when this is changed. Compressing them as " \
    "textures later starts from the AVIF, which loses a bit more quality than compressing the "     \
    "original would have."

// Covers and previews in rows, still and animated images in columns
static void gui_ui_side_bar_compress_grid(gui_t* gui) {
    settings_t* settings = gui->app->settings;
    if(!ImGui_BeginTable("###compress", 3, ImGuiTableFlags_None)) return;
    const float32_t width = gui_ui_size(gui, 75.0f);
    ImGui_TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
    ImGui_TableSetupColumnEx("", ImGuiTableColumnFlags_WidthFixed, width, 0);
    ImGui_TableSetupColumnEx("", ImGuiTableColumnFlags_WidthFixed, width, 0);

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    gui_ui_hover_text(gui, SIDE_BAR_COMPRESS_TOOLTIP, "(?)", false);
    ImGui_TableNextColumn();
    ImGui_TextUnformatted("Stills");
    ImGui_TableNextColumn();
    ImGui_TextUnformatted("Animations");

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_AlignTextToFramePadding();
    ImGui_TextUnformatted("Covers:");
    ImGui_TableNextColumn();
    gui_ui_side_bar_tex_compress_target(
        gui,
        "###tex_compress_covers",
        &settings->tex_compress_covers,
        DB_SETTINGS_COLUMN_tex_compress_covers);
    ImGui_TableNextColumn();
    gui_ui_side_bar_anim_compress(
        gui,
        "###anim_compress_covers",
        &settings->anim_compress_covers,
        DB_SETTINGS_COLUMN_anim_compress_covers);

    ImGui_TableNextRow();
    ImGui_TableNextColumn();
    ImGui_AlignTextToFramePadding();
    ImGui_TextUnformatted("Previews:");
    ImGui_TableNextColumn();
    gui_ui_side_bar_tex_compress_target(
        gui,
        "###tex_compress_previews",
        &settings->tex_compress_previews,
        DB_SETTINGS_COLUMN_tex_compress_previews);
    ImGui_TableNextColumn();
    gui_ui_side_bar_anim_compress(
        gui,
        "###anim_compress_previews",
        &settings->anim_compress_previews,
        DB_SETTINGS_COLUMN_anim_compress_previews);

    ImGui_EndTable();
}

static bool gui_ui_side_bar_tex_compress_native(gui_t* gui) {
    const images_gpu_formats_t gpu = gui_images_gpu_formats(gui);
    switch(gui->app->settings->tex_compress) {
    case TEX_COMPRESS_DISABLED:
        return true;
    case TEX_COMPRESS_ASTC:
        return gpu.astc_6x6;
    case TEX_COMPRESS_BC7:
        return gpu.bc7;
    }
    return true;
}

static void gui_ui_side_bar_tex_compress_support(gui_t* gui, m_string_ptr out) {
    const bool bc7 = gui_images_gpu_formats(gui).bc7;
    m_string_printf(
        out,
        "%s isn't supported by this GPU, images are converted to %s when loading.",
        gui->app->settings->tex_compress == TEX_COMPRESS_ASTC ? "ASTC" : "BC7",
        gui->app->settings->tex_compress == TEX_COMPRESS_ASTC && bc7 ? "BC7" : "uncompressed");
}

// Like Python, reloads every image
static void gui_ui_side_bar_images_reload(gui_t* gui) {
    gui_images_reload_all(gui);
}

static void gui_ui_side_bar_decode_gif_max(gui_t* gui) {
    settings_t* settings = gui->app->settings;
    if(ImGui_DragIntEx(
           "###image_decode_gif_max",
           &settings->image_decode_gif_max,
           0.05f,
           1,
           settings->image_decode_threads,
           "%d",
           ImGuiSliderFlags_AlwaysClamp)) {
        app_setting_changed(gui->app, DB_SETTINGS_COLUMN_image_decode_gif_max);
    }
    // Follows decode threads without saving, like Python
    settings->image_decode_gif_max = MIN(
        settings->image_decode_gif_max,
        settings->image_decode_threads);
}

static bool gui_ui_side_bar_no_zoom(gui_t* gui) {
    return !gui->app->settings->zoom_enabled;
}

static bool gui_ui_side_bar_no_gifs(gui_t* gui) {
    return !gui->app->settings->play_gifs;
}

static bool gui_ui_side_bar_no_tex_compress(gui_t* gui) {
    return gui->app->settings->tex_compress == TEX_COMPRESS_DISABLED;
}

static const side_bar_row_t rows[] = {
    SIDE_BAR_GROUP("Display"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_FLOAT, cell_image_ratio),
        .label = "Cell ratio:",
        .tooltip = "The aspect ratio to use for images in grid and kanban view. This is "
                   "width:height, AKA how many times wider the image is compared to its height. "
                   "Default is 3:1.",
        .speed = 0.02f,
        .min = 0.5f,
        .max = 5.0f,
        .format = "%.1f:1",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, fit_images),
        .label = "Fit images:",
        .tooltip = "Fit images instead of cropping. When cropping the images fill all the space "
                   "they have available, cutting off the sides a bit. When fitting the images you "
                   "see the whole image but it has some empty space at the sides.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, previews_enabled),
        .label = "Preview images:",
        .tooltip = "Downloads preview images when opening the More Info popup for games and shows "
                   "them below the main image. They are saved to disk too, and as such it can "
                   "start taking up a lot of space. Disabling this option will not delete "
                   "previously downloaded preview images from disk. Default is off.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, play_gifs),
        .label = "Play GIFs:",
        .action = gui_ui_side_bar_images_reload,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, play_gifs_unfocused),
        .label = "Play GIFs unfocused:",
        .disabled = gui_ui_side_bar_no_gifs,
    },

    SIDE_BAR_GROUP("Zoom"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, zoom_enabled),
        .label = "Zoom on hover:",
        .tooltip = "Allow zooming cover images inside info popups.\n"
                   "Tip: hold shift and scroll while hovering the image to change the zoom "
                   "amount, or hold alt while scrolling to change the zoom area.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, zoom_area),
        .label = "Zoom area:",
        .tooltip = "The size of the zoom popup compared to the main window size (uses the shorter "
                   "of the two window dimensions). Default 50%.",
        .speed = 0.2f,
        .min = 1,
        .max = 500,
        .format = "%d%%",
        .disabled = gui_ui_side_bar_no_zoom,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_FLOAT, zoom_times),
        .label = "Zoom times:",
        .tooltip = "How many times to magnify the zoomed area of the image. Default 4x.",
        .speed = 0.02f,
        .min = 1.0f,
        .max = 20.0f,
        .format = "%.1fx",
        .disabled = gui_ui_side_bar_no_zoom,
    },

    SIDE_BAR_GROUP("Loading"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, unload_offscreen_images),
        .label = "Unload off-screen:",
        .tooltip = "Unloads images from VRAM when they are not visible. Will be loaded again when "
                   "next visible. Works best together with Tex compress, so image load times are "
                   "less noticeable.",
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, preload_nearby_images),
        .label = "Preload nearby:",
        .tooltip = "Starts loading images when they aren't yet visible but are less than a window "
                   "width/height scroll away. Works best together with Tex compress, so image load "
                   "times are very short and completely unnoticeable due to preloading.",
    },

    SIDE_BAR_GROUP("Compression"),
    {
        .type = SIDE_BAR_ROW_CUSTOM,
        .label = "Tex compress:",
        .tooltip =
            "Compress textures to ASTC (6x6) or BC7, stored with Basis Universal supercompression. "
            "If supported by GPU, results in dramatically faster image loading with no perceptible "
            "loss in visual quality, at cost of more disk space for the compressed copies. It also "
            "decreases VRAM usage.\n"
            "\n"
            "ASTC:\n"
            "+ when supported takes 9x less VRAM\n"
            "- supported by few desktop GPUs, when unsupported it's converted to BC7 or uncompressed "
            "while loading\n"
            "BC7:\n"
            "+ when supported takes 4x less VRAM\n"
            "+ supported by most GPUs\n"
            "+ more likely to decrease VRAM usage than ASTC\n"
            "Visual quality tends to be equivalent.\n"
            "\n"
            "This picks the format, which images are compressed is chosen below for covers and "
            "previews, still and animated.\n"
            "\n"
            "Images are compressed in background, all game cover images will be compressed, the "
            "ones being shown first. Compressing takes time, especially so for GIFs. However, "
            "F95Checker remains fully usable while compressing, uncompressed images are displayed "
            "while they're being / waiting to be compressed, then switched out seamlessly once "
            "compressed, and next loads of this image will use the compressed version and thus be "
            "nearly instantaneous.\n"
            "\n"
            "Due to all cover images being compressed in background, comparing VRAM and space "
            "usage on a small sample size might be tricky. Generally speaking, your best bet is BC7. "
            "If you really want to compare but have more than 50-100 games, you can try:\n"
            "- Disable Startup > Refresh at start, disable Images > Texture replace\n"
            "- Close F95Checker\n"
            "- Rename your F95Checker images directory to images.bak\n"
            "- Open F95Checker\n"
            "- Select a small number of games (hold ctrl/shift and click on the games)\n"
            "- Right click > Full Recheck, this will download the images\n"
            "- Wait for all images to be compressed\n"
            "- Toggle ASTC/BC7/Disabled, re-launching F95Checker each time, to compare VRAM\n"
            "- Check file sizes in your file browser to compare space usage\n"
            "- Close F95Checker\n"
            "- Delete the F95checker images directory and rename your images.bak back",
        .draw = gui_ui_side_bar_tex_compress,
    },
    {
        .type = SIDE_BAR_ROW_INFO,
        .label = "GPU support:",
        .info = gui_ui_side_bar_tex_compress_support,
        .hidden = gui_ui_side_bar_tex_compress_native,
    },
    {
        .type = SIDE_BAR_ROW_WIDE,
        .label = "Compress covers and previews",
        .tooltip = SIDE_BAR_COMPRESS_TOOLTIP,
        .draw = gui_ui_side_bar_compress_grid,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_CHECKBOX, tex_compress_replace),
        .action = gui_ui_side_bar_images_reload,
        .label = "Texture replace:",
        .tooltip = "Remove original images after texture compression. Enabling this is "
                   "retro-active: it will delete source images for ones already compressed. Not "
                   "enabling this option means roughly double disk space usage due to duplicate "
                   "images files.",
        .disabled = gui_ui_side_bar_no_tex_compress,
    },

    SIDE_BAR_GROUP("Threads (need restart)"),
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, image_io_threads),
        .label = "I/O threads:",
        .tooltip = "How many threads will be used to fetch image files from disk. The optimal "
                   "image I/O thread count will vary based on HDD/SSD speed and affinity to random "
                   "reads. Default is 4.\n"
                   "\n"
                   "Requires an app restart to take effect.",
        .speed = 0.05f,
        .min = 1,
        .max = 16,
    },
    {
        SIDE_BAR_SETTING(SIDE_BAR_ROW_DRAG_INT, image_decode_threads),
        .label = "Decode threads:",
        .tooltip = "How many threads will be used to decode image files into pixels. The optimal "
                   "image decode thread count will vary based on CPU speed and core count. Default "
                   "is 3.\n"
                   "\n"
                   "Requires an app restart to take effect.",
        .speed = 0.05f,
        .min = 1,
        .max = 16,
    },
    {
        .type = SIDE_BAR_ROW_CUSTOM,
        .label = "Decode GIFs:",
        .tooltip = "Maximum number of GIFs that are allowed to be decode at the same time. "
                   "Choosing a value lower than 'Decode threads' will allow still images to load "
                   "sooner and faster, without being obstructed by lengthy GIF decoding. Default "
                   "is 2.\n"
                   "\n"
                   "Requires an app restart to take effect.",
        .draw = gui_ui_side_bar_decode_gif_max,
    },
};
SIDE_BAR_SECTION(side_bar_images, "Images", rows);
