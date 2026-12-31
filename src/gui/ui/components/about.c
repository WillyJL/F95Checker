#include "../_ui.h"

#include "gui/images.h"

#if PLAT_OS != PLAT_OS_WINDOWS
#include <plat/_plat_app.h>
#include <sys/utsname.h>
#endif

static const char* const about_supporters[] = {
    "FaceCrap",
    "kitty_kt",
    "laseracid",
    "ascsd",
    "GioBol",
    "Turribel",
    "leavy",
    "WhiteVanDaycare",
    "Jarulf",
    "salkrim",
    "rozzic",
    "Belfaier",
    "warez_gamez",
    "DeadMoan",
    "And 4 anons",
};

static const char* const about_contributors[] = {
    "r37r05p3C7: Tab idea and customization, timeline, many extension features",
    "littleraisins: Fixes, features and misc ideas from the (defunct) 'X' fork",
    "FaceCrap: Multiple small fixes, improvements and finetuning",
    "blackop: Proxy support, temporary ratelimit fix, linux login fix",
    "Crykon: Preview images",
    "cicklolwut: Security fixes, Linux wine/proton config, playtime stats",
    "Sam: Support from F95zone side to make much of this possible",
    "batblue: macOS suppport and feedback guy",
    "unroot: Linux support and feedback guy",
    "ploper26: Suggested HEAD requests for refreshing (no longer used)",
    "ascsd: Helped with brainstorming on some issues and gave some tips",
    "GR3ee3N: Optimized build workflows and other PRs",
    "See the full list on GitHub",
};

static const char* const about_community[] = {
    "abada25",
    "AtotehZ",
    "bitogno",
    "BrockLanders",
    "d_pedestrian",
    "Danv",
    "DarK",
    "Dfour",
    "Dukez",
    "Fauno36",
    "harem.king",
    "MillenniumEarl",
    "simple_human",
    "SirKat",
    "SmurfyBlue",
    "yohudood",
    "And others that I might be forgetting",
};

static void gui_ui_about_names(gui_t* gui, const char* const* names, size_t count) {
    for(size_t i = 0; i < count; i++) {
        if(ImGui_GetContentRegionAvail().x <
           ImGui_CalcTextSize(names[i]).x + gui_ui_size(gui, 20.0f)) {
            ImGui_Dummy((ImVec2){0.0f, 0.0f});
        }
        ImGui_BulletText("%s", names[i]);
        ImGui_SameLineEx(0.0f, gui_ui_size(gui, 16.0f));
    }
    ImGui_NewLine();
}

static void gui_ui_about_versions(gui_t* gui) {
    // The libraries of the C version, in place of Python's
    const int32_t sdl = SDL_GetVersion();
    ImGui_Text(
        "SDL %d.%d.%d",
        SDL_VERSIONNUM_MAJOR(sdl),
        SDL_VERSIONNUM_MINOR(sdl),
        SDL_VERSIONNUM_MICRO(sdl));
    if(gui->window_gpu != NULL) {
        ImGui_Text("GPU driver: %s", SDL_GetGPUDeviceDriver(gui->window_gpu));
    }
    ImGui_Text("Dear ImGui %s", ImGui_GetVersion());
#if PLAT_OS == PLAT_OS_WINDOWS
    ImGui_TextUnformatted(SDL_GetPlatform());
#else
    struct utsname name;
    if(uname(&name) == 0) {
        ImGui_Text("%s %s", name.sysname, name.release);
    } else {
        ImGui_TextUnformatted(SDL_GetPlatform());
    }
#endif
}

static void gui_ui_about_logo(gui_t* gui, float32_t size) {
    const ImVec2 min = ImGui_GetCursorScreenPos();
    const ImVec2 max = {min.x + size, min.y + size};
    const float32_t rounding = gui_ui_size(gui, gui->app->settings->style_corner_radius);
    SDL_GPUTexture* logo = gui_images_logo(gui);
    if(logo != NULL) {
        ImDrawList_AddImageRounded(
            ImGui_GetWindowDrawList(),
            (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)logo},
            min,
            max,
            (ImVec2){0.0f, 0.0f},
            (ImVec2){1.0f, 1.0f},
            IM_COL32_WHITE,
            rounding,
            ImDrawFlags_RoundCornersAll);
    } else {
        ImDrawList_AddRectFilledEx(
            ImGui_GetWindowDrawList(),
            min,
            max,
            ImGui_GetColorU32(ImGuiCol_FrameBg),
            rounding,
            ImDrawFlags_RoundCornersAll);
    }
    ImGui_Dummy((ImVec2){size, size});
}

static bool gui_ui_about_content(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    const float32_t _60 = gui_ui_size(gui, 60.0f);
    const float32_t _230 = gui_ui_size(gui, 230.0f);

    ImGui_BeginGroup();
    ImGui_Dummy((ImVec2){_60, _230});
    ImGui_SameLine();
    gui_ui_about_logo(gui, _230);
    ImGui_SameLine();
    ImGui_BeginGroup();
    ImGui_PushFont(gui->fonts.big);
    ImGui_TextUnformatted("F95Checker");
    ImGui_PopFont();
    ImGui_TextUnformatted("Version " PLAT_APP_VERSION " (" PLAT_APP_BUILD_INFO ")");
    ImGui_TextUnformatted("Made with <3 by WillyJL");
    ImGui_TextUnformatted("");
    gui_ui_about_versions(gui);
    ImGui_EndGroup();
    ImGui_SameLine();
    ImGui_Dummy((ImVec2){_60, _230});
    ImGui_EndGroup();
    ImGui_Spacing();

    const float32_t width = ImGui_GetContentRegionAvail().x;
    const float32_t button_width = (width - 2 * gui->style->ItemSpacing.x) / 3;
    if(ImGui_ButtonEx(mdi_open_in_new " F95zone Thread", (ImVec2){button_width, 0.0f})) {
        app_open_webpage(gui->app, "https://" F95ZONE_DOMAIN "/threads/44173/");
    }
    ImGui_SameLine();
    if(ImGui_ButtonEx(mdi_github " GitHub Repo", (ImVec2){button_width, 0.0f})) {
        app_open_webpage(gui->app, "https://github.com/WillyJL/F95Checker");
    }
    ImGui_SameLine();
    if(ImGui_ButtonEx(mdi_link_variant " Donate + Links", (ImVec2){button_width, 0.0f})) {
        app_open_webpage(gui->app, "https://linktr.ee/WillyJL");
    }
    ImGui_Spacing();
    ImGui_Spacing();

    ImGui_PushTextWrapPos(ImGui_GetCursorPosX() + width);
    ImGui_TextUnformatted(
        "This software is licensed under the 3rd revision of the GNU General Public License "
        "(GPLv3) and is provided to you for free. Furthermore, due to its license, it is also free "
        "as in freedom: you are free to use, study, modify and share this software in whatever way "
        "you wish as long as you keep the same license.");
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted(
        "However, F95Checker is actively developed by one person only, WillyJL, and not with the "
        "aim of profit but out of personal interest and benefit for the whole F95zone community. "
        "Donations are although greatly appreciated and aid the development of this software. You "
        "can find donation links above.");
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted(
        "If you find bugs or have some feedback, don't be afraid to let me know either on GitHub "
        "(using issues or pull requests) or on F95zone (in the thread comments or in direct "
        "messages).");
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted(
        "Please note that this software is not ( yet ;) ) officially affiliated with the F95zone "
        "platform.");
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted("");

    ImGui_PushFont(gui->fonts.big);
    const float32_t title_width = ImGui_CalcTextSize("Cool people").x;
    ImGui_SetCursorPosX((width - title_width + gui->style->ScrollbarSize) / 2);
    ImGui_TextUnformatted("Cool people");
    ImGui_PopFont();
    ImGui_Spacing();
    ImGui_Spacing();

    ImGui_TextUnformatted("Supporters:");
    gui_ui_about_names(gui, about_supporters, ARRAY_LEN(about_supporters));
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted("Contributors:");
    for(size_t i = 0; i < ARRAY_LEN(about_contributors); i++) {
        ImGui_Bullet();
        ImGui_TextUnformatted(about_contributors[i]);
    }
    ImGui_Spacing();
    ImGui_Spacing();
    ImGui_TextUnformatted("Community:");
    gui_ui_about_names(gui, about_community, ARRAY_LEN(about_community));
    ImGui_PopTextWrapPos();
    return false;
}

void gui_ui_about_open(gui_t* gui) {
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = "About F95Checker",
            .id = "about",
            .content = gui_ui_about_content,
            .closable = true,
            .weak = true,
        });
}
