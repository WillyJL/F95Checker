#include "window.h"

#include "fonts.h"
#include "ini.h"
#include "ui/ui.h"

#include <dcimgui/backends/dcimgui_impl_sdl3.h>
#include <dcimgui/backends/dcimgui_impl_sdlgpu3.h>
#include <dcimgui/dcimgui_internal.h>
#include <plat/_plat_app.h>

#define PFX "Gui"

// Validation layers and extra checks, slower and only useful to us
#ifdef NDEBUG
#define GUI_WINDOW_GPU_DEBUG (false)
#else
#define GUI_WINDOW_GPU_DEBUG (true)
#endif

#define GUI_WINDOW_DEF_SIZE (SDL_Point){1280, 720}
#define GUI_WINDOW_MIN_SIZE (SDL_Point){720, 400}

bool gui_window_is_reachable(SDL_Rect window, const SDL_Rect* displays, size_t displays_count) {
    for(size_t i = 0; i < displays_count; i++) {
        const SDL_Rect* display = &displays[i];
        // At least 1 pixel must be inside horizontally
        if(window.x >= display->x + display->w) continue;
        if(window.x + window.w <= display->x) continue;
        // The pixel above the window must be inside vertically, that's where the title bar is
        if(window.y - 1 >= display->y + display->h) continue;
        if(window.y <= display->y) continue;
        return true;
    }
    return displays_count == 0;
}

// Does nothing if the position isn't reachable anymore, e.g. after disconnecting a display
static void gui_window_restore_pos(gui_t* gui, SDL_Point pos) {
    SDL_Rect window = {.x = pos.x, .y = pos.y};
    SDL_GetWindowSize(gui->window, &window.w, &window.h);

    int count = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    SDL_Rect* displays = calloc(MAX(count, 1), sizeof(SDL_Rect));
    for(int i = 0; i < count; i++) {
        SDL_GetDisplayUsableBounds(ids[i], &displays[i]);
    }
    if(gui_window_is_reachable(window, displays, count)) {
        // Not supported on Wayland
        SDL_SetWindowPosition(gui->window, pos.x, pos.y);
    }
    free(displays);
    SDL_free(ids);
}

bool gui_window_init(gui_t* gui, m_string_ptr error) {
    m_string_t ini;
    m_string_init(ini);
    gui_ini_read(gui, ini);
    SDL_Point size;
    if(!gui_ini_get_point(ini, "Size", &size) || size.x <= 0 || size.y <= 0) {
        size = GUI_WINDOW_DEF_SIZE;
    }

    size = (SDL_Point){MAX(size.x, GUI_WINDOW_MIN_SIZE.x), MAX(size.y, GUI_WINDOW_MIN_SIZE.y)};
    int32_t maximized = 0;
    gui_ini_get_int(ini, "Maximized", &maximized);
    gui->window_state.windowed_size = size;
    gui->window_state.maximized = maximized != 0;
    // Logged once read, whatever it is
    gui->window_state.refresh_rate = -1.0f;

    // TODO: check if other platforms flash before the first frame, it can't be drawn while hidden
    gui->window = SDL_CreateWindow(
        PLAT_APP_NAME " WIP C Rewrite",
        size.x,
        size.y,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN |
            (gui->window_state.maximized ? SDL_WINDOW_MAXIMIZED : 0));
    if(gui->window == NULL) {
        gui_perror("SDL_CreateWindow()");
        m_string_printf(error, "Can't create the window: %s", SDL_GetError());
        m_string_clear(ini);
        return false;
    }
    SDL_SetWindowMinimumSize(gui->window, GUI_WINDOW_MIN_SIZE.x, GUI_WINDOW_MIN_SIZE.y);
    SDL_Point pos;
    if(gui_ini_get_point(ini, "ScreenPos", &pos)) {
        gui_window_restore_pos(gui, pos);
    }
    gui->window_state.screen_pos = (SDL_Point){0, 0};
    SDL_GetWindowPosition(
        gui->window,
        &gui->window_state.screen_pos.x,
        &gui->window_state.screen_pos.y);
    SDL_SetWindowIcon(gui->window, gui->icons.icon);

    gui->window_gpu = SDL_CreateGPUDevice(
        SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_METALLIB,
        GUI_WINDOW_GPU_DEBUG,
        NULL);
    if(gui->window_gpu == NULL) {
        gui_perror("SDL_CreateGPUDevice()");
        m_string_printf(
            error,
            "No supported graphics driver was found, " PLAT_APP_NAME
            " needs Vulkan, Direct3D 12 or Metal: %s",
            SDL_GetError());
        m_string_clear(ini);
        SDL_DestroyWindow(gui->window);
        return false;
    }

    if(!SDL_ClaimWindowForGPUDevice(gui->window_gpu, gui->window)) {
        gui_perror("SDL_ClaimWindowForGPUDevice()");
        m_string_printf(error, "Can't draw to the window with the GPU: %s", SDL_GetError());
        m_string_clear(ini);
        SDL_DestroyGPUDevice(gui->window_gpu);
        SDL_DestroyWindow(gui->window);
        return false;
    }
    PLAT_LOG_D(PFX, "Created window, GPU driver '%s'", SDL_GetGPUDeviceDriver(gui->window_gpu));
    gui_window_set_vsync(gui, gui->app->settings->vsync);
    gui_window_update_refresh_rate(gui);

    IMGUI_CHECKVERSION();
    ImGui_CreateContext(NULL);
    gui->io = ImGui_GetIO();
    gui->style = ImGui_GetStyle();
    gui->window_state.prev_size = (SDL_Point){0, 0};
    gui->window_state.scroll_energy = (ImVec2){0.0f, 0.0f};
    // Loaded and saved by us, to include the window position
    gui->io->IniFilename = NULL;
    gui->io->LogFilename = NULL;
    ImGui_LoadIniSettingsFromMemory(m_string_get_cstr(ini), m_string_size(ini));
    m_string_clear(ini);

    gui_fonts_init(gui);

    ImGui_ImplSDL3_InitForSDLGPU(gui->window);
    ImGui_ImplSDLGPU3_InitInfo init_info = {};
    init_info.Device = gui->window_gpu;
    init_info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(gui->window_gpu, gui->window);
    init_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    ImGui_ImplSDLGPU3_Init(&init_info);

    return true;
}

void gui_window_show(gui_t* gui) {
    if(SDL_GetWindowFlags(gui->window) & SDL_WINDOW_HIDDEN) {
        // Window managers can place it somewhere else when shown again
        const SDL_Point pos = gui->window_state.screen_pos;
        SDL_ShowWindow(gui->window);
        gui_window_restore_pos(gui, pos);
    }
    if(SDL_GetWindowFlags(gui->window) & SDL_WINDOW_MINIMIZED) {
        SDL_RestoreWindow(gui->window);
    }
    SDL_RaiseWindow(gui->window);
}

void gui_window_hide(gui_t* gui) {
    // Only the tray could show it again
    if(gui->tray == NULL) {
        PLAT_LOG_D(PFX, "Not hiding the window without a tray");
        return;
    }
    SDL_HideWindow(gui->window);
}

void gui_window_set_vsync(gui_t* gui, bool vsync) {
    PLAT_LOG_T(PFX, "VSync %s", vsync ? "enabled" : "disabled");
    SDL_SetGPUSwapchainParameters(
        gui->window_gpu,
        gui->window,
        SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
        vsync ? SDL_GPU_PRESENTMODE_VSYNC : SDL_GPU_PRESENTMODE_MAILBOX);
}

void gui_window_process_event(gui_t* gui, SDL_Event* event) {
    if(event->type == SDL_EVENT_MOUSE_WHEEL &&
       event->window.windowID == SDL_GetWindowID(gui->window)) {
        gui->window_state.wheel_fractional = event->wheel.x != truncf(event->wheel.x) ||
                                             event->wheel.y != truncf(event->wheel.y);
        // Handle wheel events locally to apply scroll settings
        event->wheel.x *= gui->app->settings->scroll_amount;
        event->wheel.y *= gui->app->settings->scroll_amount;
        if(gui->app->settings->scroll_smooth) {
            // Immediately stop if direction changes
            if(gui->window_state.scroll_energy.x * event->wheel.x < 0.0f) {
                gui->window_state.scroll_energy.x = 0.0f;
            }
            if(gui->window_state.scroll_energy.y * event->wheel.y < 0.0f) {
                gui->window_state.scroll_energy.y = 0.0f;
            }
        }
        gui->window_state.scroll_energy.x += event->wheel.x;
        gui->window_state.scroll_energy.y += event->wheel.y;
        return;
    }

    if(event->type >= SDL_EVENT_WINDOW_FIRST && event->type <= SDL_EVENT_WINDOW_LAST &&
       event->window.windowID == SDL_GetWindowID(gui->window)) {
        gui_window_track(gui, &event->window, SDL_GetWindowFlags(gui->window));
    }
    if((event->type == SDL_EVENT_WINDOW_DISPLAY_CHANGED &&
        event->window.windowID == SDL_GetWindowID(gui->window)) ||
       event->type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED) {
        gui_window_update_refresh_rate(gui);
    }

    // Relative mode keeps the position in the window, the motion goes on past it
    if(event->type == SDL_EVENT_MOUSE_MOTION && gui->window_state.infinite_drag &&
       event->motion.windowID == SDL_GetWindowID(gui->window)) {
        gui->window_state.infinite_drag_pos.x += event->motion.xrel;
        gui->window_state.infinite_drag_pos.y += event->motion.yrel;
        event->motion.x = gui->window_state.infinite_drag_pos.x;
        event->motion.y = gui->window_state.infinite_drag_pos.y;
    }

    if(event->type == SDL_EVENT_DROP_FILE &&
       event->drop.windowID == SDL_GetWindowID(gui->window) && event->drop.data != NULL) {
        gui_ui_drop(gui, event->drop.data);
        return;
    }

    ImGui_ImplSDL3_ProcessEvent(event);
}

void gui_window_track(gui_t* gui, const SDL_WindowEvent* event, SDL_WindowFlags flags) {
    // Minimizing leaves it as it was, as it's maximized again after
    if(event->type == SDL_EVENT_WINDOW_MAXIMIZED) {
        gui->window_state.maximized = true;
    } else if(event->type == SDL_EVENT_WINDOW_RESTORED) {
        gui->window_state.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    }
    // Like SDL keeps the floating size to restore to
    const SDL_WindowFlags not_windowed = SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED |
                                         SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN;
    if(flags & not_windowed) return;
    if(event->type == SDL_EVENT_WINDOW_MOVED) {
        gui->window_state.screen_pos = (SDL_Point){event->data1, event->data2};
    } else if(event->type == SDL_EVENT_WINDOW_RESIZED) {
        gui->window_state.windowed_size = (SDL_Point){event->data1, event->data2};
    }
}

void gui_window_update_refresh_rate(gui_t* gui) {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(gui->window));
    const float32_t refresh_rate = mode != NULL ? mode->refresh_rate : 0.0f;
    if(refresh_rate == gui->window_state.refresh_rate) return;
    if(refresh_rate > 0.0f) {
        PLAT_LOG_D(PFX, "Refresh rate %.2f Hz", (double)refresh_rate);
    } else {
        PLAT_LOG_D(PFX, "Refresh rate unknown, pacing as 60 Hz");
    }
    gui->window_state.refresh_rate = refresh_rate;
}

uint64_t gui_window_frame_ns(float32_t refresh_rate) {
    if(refresh_rate <= 0.0f) {
        refresh_rate = 60.0f;
    }
    return (uint64_t)((double)SDL_NS_PER_SECOND / (double)CLAMP(refresh_rate, 24.0f, 1000.0f));
}

// Only DragScalar(), which all the Drag widgets use, makes an item active with this mask, and
// only with the left button
static bool gui_window_is_dragging_value(void) {
    const ImGuiContext* ctx = ImGui_GetCurrentContext();
    return ctx->ActiveId != 0 && ctx->ActiveIdSource == ImGuiInputSource_Mouse &&
           ctx->ActiveIdUsingNavDirMask == ((1 << ImGuiDir_Left) | (1 << ImGuiDir_Right)) &&
           ImGui_IsMouseDragging(ImGuiMouseButton_Left, 1.0f);
}

void gui_window_infinite_drag(gui_t* gui) {
    // The mouse otherwise stops at the screen edges, and some compositors like Mutter send a
    // leave that releases the button at the window edges
    const bool dragging = gui_window_is_dragging_value();
    if(dragging == gui->window_state.infinite_drag) {
        return;
    }
    gui->window_state.infinite_drag = dragging;
    if(dragging) {
        gui->window_state.infinite_drag_pos = gui->io->MousePos;
        gui->window_state.infinite_drag_start = gui->io->MouseClickedPos[ImGuiMouseButton_Left];
        SDL_SetWindowRelativeMouseMode(gui->window, true);
    } else {
        // Back where the drag began, leaving relative mode moves the cursor to the warped position
        const ImVec2 start = gui->window_state.infinite_drag_start;
        SDL_WarpMouseInWindow(gui->window, start.x, start.y);
        SDL_SetWindowRelativeMouseMode(gui->window, false);
        ImGuiIO_AddMousePosEvent(gui->io, start.x, start.y);
    }
}

bool gui_window_should_draw(gui_t* gui) {
    return (SDL_GetWindowFlags(gui->window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) == 0;
}

void gui_window_new_frame(gui_t* gui) {
    UNUSED(gui);

    // Apply smooth scrolling
    ImVec2 scroll_now;
    if(gui->app->settings->scroll_smooth) {
        if(ABS(gui->window_state.scroll_energy.x) > 0.01f) {
            scroll_now.x = gui->window_state.scroll_energy.x * gui->io->DeltaTime *
                           gui->app->settings->scroll_smooth_speed;
            gui->window_state.scroll_energy.x -= scroll_now.x;
        } else {
            // Cutoff smoothing when it's basically stopped
            scroll_now.x = 0.0f;
            gui->window_state.scroll_energy.x = 0.0f;
        }
        if(ABS(gui->window_state.scroll_energy.y) > 0.01f) {
            scroll_now.y = gui->window_state.scroll_energy.y * gui->io->DeltaTime *
                           gui->app->settings->scroll_smooth_speed;
            gui->window_state.scroll_energy.y -= scroll_now.y;
        } else {
            // Cutoff smoothing when it's basically stopped
            scroll_now.y = 0.0f;
            gui->window_state.scroll_energy.y = 0.0f;
        }
    } else {
        scroll_now = gui->window_state.scroll_energy;
        gui->window_state.scroll_energy = (ImVec2){0, 0};
    }
    gui->io->MouseWheel = scroll_now.y;
    gui->io->MouseWheelH = -scroll_now.x;

    // Hand cursor when hovering buttons and similar
    if(ImGui_IsAnyItemHovered()) {
        ImGui_SetMouseCursor(ImGuiMouseCursor_Hand);
    }

    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui_NewFrame();

    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Once);
    SDL_Point window_size;
    SDL_GetWindowSize(gui->window, &window_size.x, &window_size.y);
    if(window_size.x != gui->window_state.prev_size.x ||
       window_size.y != gui->window_state.prev_size.y) {
        ImGui_SetNextWindowSize(
            (ImVec2){(float32_t)window_size.x, (float32_t)window_size.y},
            ImGuiCond_Always);
        gui->window_state.prev_size = window_size;
    }

    ImGui_PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui_Begin(
        PLAT_APP_NAME,
        NULL,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse);
    ImGui_PopStyleVar();
}

uint64_t gui_window_render(gui_t* gui) {
    ImGui_End();

    ImGui_Render();
    ImDrawData* draw_data = ImGui_GetDrawData();

    SDL_GPUCommandBuffer* command_buffer = SDL_AcquireGPUCommandBuffer(gui->window_gpu);
    SDL_GPUTexture* swapchain_texture = NULL;
    const uint64_t wait_start = SDL_GetTicksNS();
    SDL_AcquireGPUSwapchainTexture(command_buffer, gui->window, &swapchain_texture, NULL, NULL);
    const uint64_t wait = SDL_GetTicksNS() - wait_start;

    if(swapchain_texture != NULL) {
        ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, command_buffer);

        SDL_GPUColorTargetInfo color_target_infos = {};
        color_target_infos.texture = swapchain_texture;
        color_target_infos.load_op = SDL_GPU_LOADOP_DONT_CARE;
        color_target_infos.store_op = SDL_GPU_STOREOP_STORE;
        color_target_infos.mip_level = 0;
        color_target_infos.layer_or_depth_plane = 0;
        color_target_infos.cycle = false;
        SDL_GPURenderPass* render_pass = SDL_BeginGPURenderPass(
            command_buffer,
            &color_target_infos,
            1,
            NULL);

        ImGui_ImplSDLGPU3_RenderDrawData(draw_data, command_buffer, render_pass);

        SDL_EndGPURenderPass(render_pass);

        SDL_SubmitGPUCommandBuffer(command_buffer);
    } else {
        SDL_CancelGPUCommandBuffer(command_buffer);
    }

    if(gui->io->WantSaveIniSettings) {
        gui_ini_save(gui);
    }
    return wait;
}

void gui_window_free(gui_t* gui) {
    gui_ini_save(gui);

    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    gui_fonts_free(gui);
    ImGui_DestroyContext(NULL);

    SDL_ReleaseWindowFromGPUDevice(gui->window_gpu, gui->window);
    SDL_DestroyGPUDevice(gui->window_gpu);
    SDL_DestroyWindow(gui->window);
}
