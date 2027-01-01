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

// In rows, each name only goes on the same row if it fits, as anything placed past the edge (even
// the start of a new row) would make the popup wider
static void gui_ui_about_names(gui_t* gui, const char* const* names, size_t count) {
    const float32_t width = ImGui_GetContentRegionAvail().x;
    const float32_t gap = gui_ui_size(gui, 16.0f);
    float32_t used = 0.0f;
    for(size_t i = 0; i < count; i++) {
        // Like ImGui_BulletText() sizes itself
        const float32_t name_width = ImGui_GetFontSize() + ImGui_CalcTextSize(names[i]).x +
                                     gui->style->FramePadding.x * 2.0f;
        if(i > 0 && used + gap + name_width <= width) {
            ImGui_SameLineEx(0.0f, gap);
            used += gap + name_width;
        } else {
            used = name_width;
        }
        ImGui_BulletText("%s", names[i]);
    }
}

static void gui_ui_about_versions(gui_t* gui, m_string_list_t lines) {
    // The libraries of the C version, in place of Python's
    const int32_t sdl = SDL_GetVersion();
    m_string_printf(
        *m_string_list_push_back_new(lines),
        "SDL %d.%d.%d",
        SDL_VERSIONNUM_MAJOR(sdl),
        SDL_VERSIONNUM_MINOR(sdl),
        SDL_VERSIONNUM_MICRO(sdl));
    if(gui->window_gpu != NULL) {
        m_string_printf(
            *m_string_list_push_back_new(lines),
            "SDL GPU driver: %s",
            SDL_GetGPUDeviceDriver(gui->window_gpu));
    }
    m_string_printf(*m_string_list_push_back_new(lines), "Dear ImGui %s", ImGui_GetVersion());
#ifdef WEBVIEW_QT_VERSION
    // What the integrated browser was built with, it runs in its own process
    m_string_set_cstr(
        *m_string_list_push_back_new(lines),
        "Qt " WEBVIEW_QT_VERSION " (integrated browser)");
#endif
#if PLAT_OS == PLAT_OS_WINDOWS
    m_string_set_cstr(*m_string_list_push_back_new(lines), SDL_GetPlatform());
#else
    struct utsname name;
    if(uname(&name) == 0) {
        m_string_printf(*m_string_list_push_back_new(lines), "%s %s", name.sysname, name.release);
    } else {
        m_string_set_cstr(*m_string_list_push_back_new(lines), SDL_GetPlatform());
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

// The logo as tall as the lines next to it, centered together with some room on the sides
static void gui_ui_about_header(gui_t* gui) {
    static const char* const title = "F95Checker";
    m_string_list_t lines;
    m_string_list_init(lines);
    m_string_ptr version = *m_string_list_push_back_new(lines);
    m_string_set_cstr(version, "Version " PLAT_APP_VERSION);
    if(strcmp(PLAT_APP_CHANNEL, "beta") == 0) {
        m_string_cat_cstr(version, " beta " XSTR(PLAT_APP_BUILD));
    } else if(strcmp(PLAT_APP_CHANNEL, "dev") == 0) {
        m_string_cat_cstr(version, " dev");
    }
    m_string_set_cstr(*m_string_list_push_back_new(lines), "(" PLAT_APP_BUILD_INFO ")");
    m_string_set_cstr(*m_string_list_push_back_new(lines), "Made with <3 by WillyJL");
    m_string_list_push_back_new(lines);
    gui_ui_about_versions(gui, lines);

    ImGui_PushFont(gui->fonts.big);
    float32_t text_width = ImGui_CalcTextSize(title).x;
    float32_t height = ImGui_GetTextLineHeightWithSpacing();
    ImGui_PopFont();
    for each(m_string_t*, line, m_string_list_t, lines) {
        text_width = MAX(text_width, ImGui_CalcTextSize(m_string_get_cstr(*line)).x);
        height += ImGui_GetTextLineHeightWithSpacing();
    }
    height -= gui->style->ItemSpacing.y;

    const float32_t room = gui_ui_size(gui, 40.0f);
    const float32_t spacing = gui->style->ItemSpacing.x;
    // The gap between the logo and the text is in the middle of the popup
    const float32_t half = MAX(height, text_width) + spacing / 2;
    const ImVec2 start = ImGui_GetCursorPos();
    // Sizes the popup, the block is then drawn inside it so centering never makes it grow
    ImGui_Dummy((ImVec2){room + half * 2 + room, height});
    const float32_t middle = MAX(start.x + room + half, ImGui_GetWindowWidth() / 2);
    ImGui_SetCursorPos((ImVec2){middle - spacing / 2 - height, start.y});
    gui_ui_about_logo(gui, height);
    ImGui_SameLine();
    ImGui_BeginGroup();
    ImGui_PushFont(gui->fonts.big);
    ImGui_TextUnformatted(title);
    ImGui_PopFont();
    for each(m_string_t*, line, m_string_list_t, lines) {
        ImGui_TextUnformatted(m_string_get_cstr(*line));
    }
    ImGui_EndGroup();
    m_string_list_clear(lines);
}

static bool gui_ui_about_content(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    gui_ui_about_header(gui);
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
