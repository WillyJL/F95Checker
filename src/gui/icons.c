#include "icons.h"

#include <SDL3_image/SDL_image.h>

#define PFX "Gui"

// The window and notification icon, notifications pass it as a file
const uint8_t gui_icons_icon_png[] = {
#embed "../../resources/icons/icon.png"
};
const size_t gui_icons_icon_png_size = sizeof(gui_icons_icon_png);

static const uint8_t gui_icons_logo_png[] = {
#embed "../../resources/icons/logo.png"
};
static const uint8_t gui_icons_paused_png[] = {
#embed "../../resources/icons/paused.png"
};
static const uint8_t gui_icons_refreshing1_png[] = {
#embed "../../resources/icons/refreshing1.png"
};
static const uint8_t gui_icons_refreshing2_png[] = {
#embed "../../resources/icons/refreshing2.png"
};
static const uint8_t gui_icons_refreshing3_png[] = {
#embed "../../resources/icons/refreshing3.png"
};
static const uint8_t gui_icons_refreshing4_png[] = {
#embed "../../resources/icons/refreshing4.png"
};
static const uint8_t gui_icons_refreshing5_png[] = {
#embed "../../resources/icons/refreshing5.png"
};
static const uint8_t gui_icons_refreshing6_png[] = {
#embed "../../resources/icons/refreshing6.png"
};
static const uint8_t gui_icons_refreshing7_png[] = {
#embed "../../resources/icons/refreshing7.png"
};
static const uint8_t gui_icons_refreshing8_png[] = {
#embed "../../resources/icons/refreshing8.png"
};
static const uint8_t gui_icons_refreshing9_png[] = {
#embed "../../resources/icons/refreshing9.png"
};
static const uint8_t gui_icons_refreshing10_png[] = {
#embed "../../resources/icons/refreshing10.png"
};
static const uint8_t gui_icons_refreshing11_png[] = {
#embed "../../resources/icons/refreshing11.png"
};
static const uint8_t gui_icons_refreshing12_png[] = {
#embed "../../resources/icons/refreshing12.png"
};
static const uint8_t gui_icons_refreshing13_png[] = {
#embed "../../resources/icons/refreshing13.png"
};
static const uint8_t gui_icons_refreshing14_png[] = {
#embed "../../resources/icons/refreshing14.png"
};
static const uint8_t gui_icons_refreshing15_png[] = {
#embed "../../resources/icons/refreshing15.png"
};
static const uint8_t gui_icons_refreshing16_png[] = {
#embed "../../resources/icons/refreshing16.png"
};

// Embedded as PNG and decoded here, raw pixels would take up megabytes of the binary
static SDL_Surface* gui_icons_decode(const uint8_t* png, size_t size, const char* name) {
    SDL_Surface* decoded = IMG_Load_IO(SDL_IOFromConstMem(png, size), true);
    // Only fails on broken embedded data or out of memory
    if(decoded == NULL) plat_crash("Can't decode icon %s: %s", name, SDL_GetError());
    // Used as tightly packed RGBA by the logo texture
    SDL_Surface* surface = SDL_ConvertSurface(decoded, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(decoded);
    if(surface == NULL) plat_crash("Can't convert icon %s: %s", name, SDL_GetError());
    return surface;
}

#define GUI_ICONS_DECODE(icon_name) \
    gui_icons_decode(gui_icons_##icon_name##_png, sizeof(gui_icons_##icon_name##_png), #icon_name)

void gui_icons_init(gui_t* gui) {
    gui->icons.icon = GUI_ICONS_DECODE(icon);
    gui->icons.logo = GUI_ICONS_DECODE(logo);
    gui->icons.paused = GUI_ICONS_DECODE(paused);
    gui->icons.refreshing[0] = GUI_ICONS_DECODE(refreshing1);
    gui->icons.refreshing[1] = GUI_ICONS_DECODE(refreshing2);
    gui->icons.refreshing[2] = GUI_ICONS_DECODE(refreshing3);
    gui->icons.refreshing[3] = GUI_ICONS_DECODE(refreshing4);
    gui->icons.refreshing[4] = GUI_ICONS_DECODE(refreshing5);
    gui->icons.refreshing[5] = GUI_ICONS_DECODE(refreshing6);
    gui->icons.refreshing[6] = GUI_ICONS_DECODE(refreshing7);
    gui->icons.refreshing[7] = GUI_ICONS_DECODE(refreshing8);
    gui->icons.refreshing[8] = GUI_ICONS_DECODE(refreshing9);
    gui->icons.refreshing[9] = GUI_ICONS_DECODE(refreshing10);
    gui->icons.refreshing[10] = GUI_ICONS_DECODE(refreshing11);
    gui->icons.refreshing[11] = GUI_ICONS_DECODE(refreshing12);
    gui->icons.refreshing[12] = GUI_ICONS_DECODE(refreshing13);
    gui->icons.refreshing[13] = GUI_ICONS_DECODE(refreshing14);
    gui->icons.refreshing[14] = GUI_ICONS_DECODE(refreshing15);
    gui->icons.refreshing[15] = GUI_ICONS_DECODE(refreshing16);
    PLAT_LOG_T(PFX, "Loaded icons");
}

void gui_icons_free(gui_t* gui) {
    SDL_DestroySurface(gui->icons.icon);
    SDL_DestroySurface(gui->icons.logo);
    SDL_DestroySurface(gui->icons.paused);
    for(size_t i = 0; i < ARRAY_LEN(gui->icons.refreshing); i++) {
        SDL_DestroySurface(gui->icons.refreshing[i]);
    }
}
