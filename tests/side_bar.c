#define TEST_SUITE "side_bar"
#include "gui_env.h"

#include <dcimgui/dcimgui_internal.h>

static bool side_bar_open_all;

static void side_bar_draw(gui_t* gui) {
    gui_ui_side_bar(gui);

    // Opens every collapsing header of the settings for the next frame, appending to their child
    // window so the ids are the same
    if(side_bar_open_all) {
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
        ImGui_BeginChild("Settings", (ImVec2){0.0f, 0.0f}, ImGuiChildFlags_None, 0);
        for(size_t i = 0; i < ARRAY_LEN(sections); i++) {
            ImGuiStorage_SetInt(ImGui_GetStateStorage(), ImGui_GetID(sections[i]), 1);
        }
        ImGui_EndChild();
        side_bar_open_all = false;
    }
}

TEST(draws_all_sections) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    app_label_create(env.app);
    side_bar_open_all = true;
    gui_env_frames(&env, 3);
    // A table for each opened section plus the background one
    const int32_t tables = ImGui_GetCurrentContext()->Tables.Buf.Size;
    gui_env_free(&env);
    CHECK_INT(tables, 12);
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
