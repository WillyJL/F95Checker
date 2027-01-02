#define TEST_SUITE "icons"
#include "test.h"

#include "gui/icons.h"

// Tightly packed RGBA of the size of the PNG, with something drawn in it
static bool icons_valid(const SDL_Surface* surface, int32_t size) {
    if(surface == NULL || surface->format != SDL_PIXELFORMAT_RGBA32) return false;
    if(surface->w != size || surface->h != size || surface->pitch != size * 4) return false;
    const uint32_t* pixels = surface->pixels;
    for(int32_t i = 1; i < size * size; i++) {
        if(pixels[i] != pixels[0]) return true;
    }
    return false;
}

TEST(decoded) {
    gui_t gui = {0};
    gui_icons_init(&gui);
    const bool icon = icons_valid(gui.icons.icon, 824);
    const bool logo = icons_valid(gui.icons.logo, 512);
    const bool paused = icons_valid(gui.icons.paused, 512);
    bool refreshing = true;
    for(size_t i = 0; i < ARRAY_LEN(gui.icons.refreshing); i++) {
        refreshing &= icons_valid(gui.icons.refreshing[i], 256);
    }
    gui_icons_free(&gui);
    CHECK(icon);
    CHECK(logo);
    CHECK(paused);
    CHECK(refreshing);
}
