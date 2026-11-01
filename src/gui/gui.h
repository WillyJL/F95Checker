#pragma once

#include <dcimgui/dcimgui.h>
#include <fonts/mdi.h>
#include <plat/plat.h>
#include <SDL3/SDL.h>

#include "db/db.h"
#include "game/game.h"
#include "settings/settings.h"
#include "types/label.h"
#include "types/tab.h"

typedef struct {
    db_t* db;
    settings_t* settings;
    game_ptr_dict_ptr games;
    label_list_ptr labels;
    tab_list_ptr tabs;

    SDL_Tray* tray;
    SDL_TrayMenu* tray_menu;
    struct {
        SDL_TrayEntry* watermark;
        SDL_TrayEntry* next_refresh;
        SDL_TrayEntry* refresh_now;
        SDL_TrayEntry* toggle_pause;
        SDL_TrayEntry* toggle_gui;
        SDL_TrayEntry* quit;
    } tray_items;
    struct {
        m_string_t next_refresh_str;
        bool prev_bg;
        bool prev_paused;
        bool prev_refreshing;
    } tray_state;

    SDL_Window* window;
    SDL_GPUDevice* window_gpu;
    struct {
        ImVec2 scroll_energy;
        SDL_Point prev_size;
    } window_state;

    ImGuiIO* io;
    ImGuiStyle* style;

    struct {
        tab_ptr current_tab;
        tab_ptr dragging_tab;
        game_index_t game_index;
        bool need_game_index_rebuild;
        bool is_filtering;
        float32_t ghost_columns_enabled_count;
        bool columns_enabled[22];
        bool prev_manual_sort;
    } ui_state;

    struct {
        ImFont* base;
        ImFont* mono;
    } fonts;

    struct {
        SDL_Surface* icon;
        SDL_Surface* logo;
        SDL_Surface* paused;
        SDL_Surface* refreshing[16];
    } icons;

    bool should_close;
    bool background_mode;
} gui_t;

gui_t* gui_init(
    db_t* db,
    settings_t* settings,
    game_ptr_dict_ptr games,
    label_list_ptr labels,
    tab_list_ptr tabs);

bool gui_should_close(gui_t* gui);
void gui_tick(gui_t* gui);

void gui_free(gui_t* gui);

#define gui_perror(s) PLAT_LOG_E("GUI", "%s: %s", s, SDL_GetError())
