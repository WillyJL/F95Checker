#define TEST_SUITE "styles"
#include "test.h"

#include "gui/ui/ui.h"

TEST(interface_scaling) {
    plat_path_t* dir = test_temp_dir_init();
    app_t* app = app_init(dir, NULL);
    gui_t gui = {.app = app};
    ImGui_CreateContext(NULL);
    gui.io = ImGui_GetIO();
    gui.io->IniFilename = NULL;
    gui.style = ImGui_GetStyle();
    gui_ui_init(&gui);

    app->settings->style_corner_radius = 6;
    gui_ui_apply_styles(&gui);
    const ImGuiStyle base = *gui.style;
    CHECK_FLOAT(base.ScrollbarSize, 10.0f);
    CHECK_FLOAT(base.ScrollbarPadding, 3.0f);
    CHECK_FLOAT(base.FrameBorderSize, 1.2f);
    CHECK_FLOAT(base.FrameRounding, 6.0f);
    CHECK_FLOAT(base.ItemSpacing.x, base.ItemSpacing.y);

    // Applied more than once, must not add up
    app->settings->interface_scaling = 2.0f;
    gui_ui_apply_styles(&gui);
    gui_ui_apply_styles(&gui);
    CHECK_FLOAT(gui.style->FontScaleMain, 2.0f);
    CHECK_FLOAT(gui.style->WindowPadding.x, 2.0f * base.WindowPadding.x);
    CHECK_FLOAT(gui.style->FramePadding.y, 2.0f * base.FramePadding.y);
    CHECK_FLOAT(gui.style->ItemSpacing.x, 2.0f * base.ItemSpacing.x);
    CHECK_FLOAT(gui.style->CellPadding.x, 2.0f * base.CellPadding.x);
    CHECK_FLOAT(gui.style->IndentSpacing, 2.0f * base.IndentSpacing);
    CHECK_FLOAT(gui.style->ScrollbarSize, 20.0f);
    CHECK_FLOAT(gui.style->ScrollbarPadding, 6.0f);
    CHECK_FLOAT(gui.style->FrameBorderSize, 2.4f);
    CHECK_FLOAT(gui.style->FrameRounding, 12.0f);

    // Lines keep fractions, and never disappear
    app->settings->interface_scaling = 1.5f;
    gui_ui_apply_styles(&gui);
    CHECK_FLOAT(gui.style->FrameBorderSize, 1.8f);
    app->settings->interface_scaling = 0.5f;
    gui_ui_apply_styles(&gui);
    CHECK_FLOAT(gui.style->FrameBorderSize, 1.0f);
    CHECK_FLOAT(gui.style->InputTextCursorSize, 1.0f);
    CHECK_FLOAT(gui.style->WindowPadding.x, 0.5f * base.WindowPadding.x);

    app->settings->interface_scaling = 1.0f;
    gui_ui_apply_styles(&gui);
    CHECK(memcmp(gui.style, &base, sizeof(base)) == 0);

    gui_ui_free(&gui);
    ImGui_DestroyContext(NULL);
    app_free(app);
    test_temp_dir_free(dir);
}
