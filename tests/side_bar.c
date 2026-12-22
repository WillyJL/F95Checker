#define TEST_SUITE "side_bar"
#include "gui_env.h"

#include <dcimgui/dcimgui_internal.h>

static void side_bar_draw(gui_t* gui) {
    gui_ui_side_bar(gui);
}

// Opens every collapsing header of the settings, so all sections get drawn
static void side_bar_open_all(gui_env_t* env) {
    static const char* sections[] = {
        "Browser",
        "Extension",
        "Images",
        "Interface",
        "Labels",
        "Manage",
        "Proxy",
        "Refresh",
        "Startup",
        "Style",
        "Tabs",
    };
    gui_env_frame(env);
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        ImGuiWindow* window = ctx->Windows.Data[i];
        if(strstr(window->Name, "/Settings_") == NULL) continue;
        for(size_t j = 0; j < ARRAY_LEN(sections); j++) {
            ImGuiStorage_SetInt(&window->StateStorage, ImGuiWindow_GetID(window, sections[j]), 1);
        }
    }
    gui_env_frames(env, 2);
}

TEST(draws_all_sections) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    app_label_create(env.app);
    side_bar_open_all(&env);
    const bool settings_shown = ImGui_GetCurrentContext()->Windows.Size > 0;
    gui_env_free(&env);
    CHECK(settings_shown);
}

TEST(timestamp_format) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    m_string_t out;
    m_string_init(out);

    gui_ui_timestamp_format(&env.gui, 0, out);
    const bool never = m_string_empty_p(out);
    m_string_set(env.app->settings->timestamp_format, "%Y");
    gui_ui_timestamp_format(&env.gui, 1700000000, out);
    m_string_t year;
    m_string_init_set(year, out);
    m_string_set(env.app->settings->timestamp_format, "%c%c%c%c%c%c%c%c%c%c%c%c%c%c%c%c");
    gui_ui_timestamp_format(&env.gui, 1700000000, out);
    m_string_t bad;
    m_string_init_set(bad, out);

    gui_env_free(&env);
    CHECK(never);
    CHECK_MSTR(year, "2023");
    CHECK_MSTR(bad, "Bad format!");
    m_string_clear(out);
    m_string_clear(year);
    m_string_clear(bad);
}
