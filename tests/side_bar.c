#define TEST_SUITE "side_bar"
#include "gui_env.h"

#include "gui/ui/components/_side_bar.h"

#include <dcimgui/dcimgui_internal.h>

static bool side_bar_open_all;
static bool side_bar_network_open;

static void side_bar_draw(gui_env_t* env) {
    gui_ui_side_bar(&env->gui);

    // Opens every collapsing header of the settings for the next frame, appending to their child
    // window so the ids are the same
    if(side_bar_open_all) {
        ImGui_BeginChild("Settings", (ImVec2){0.0f, 0.0f}, ImGuiChildFlags_None, 0);
        for(size_t i = 0; i < side_bar_sections_count; i++) {
            ImGuiStorage_SetInt(
                ImGui_GetStateStorage(),
                ImGui_GetID(side_bar_sections[i]->name),
                1);
        }
        ImGui_EndChild();
        side_bar_open_all = false;
    }
    ImGui_BeginChild("Settings", (ImVec2){0.0f, 0.0f}, ImGuiChildFlags_None, 0);
    side_bar_network_open = ImGuiStorage_GetInt(ImGui_GetStateStorage(), ImGui_GetID("Network"), 0);
    ImGui_EndChild();
}

TEST(draws_all_sections) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    app_label_create(env.app);
    side_bar_open_all = true;
    gui_env_frames(&env, 3);
    // At least a table of rows in each section, but the labels one which has none
    const int32_t tables = ImGui_GetCurrentContext()->Tables.Buf.Size;
    gui_env_free(&env);
    CHECK(tables >= (int32_t)side_bar_sections_count - 1);
}

TEST(search_match) {
    const char* texts[] = {"Proxy", NULL, "Host:", "Domain or IP address"};
    CHECK(gui_ui_side_bar_search_match("", texts, ARRAY_LEN(texts)));
    CHECK(gui_ui_side_bar_search_match("  ", texts, ARRAY_LEN(texts)));
    CHECK(gui_ui_side_bar_search_match("host", texts, ARRAY_LEN(texts)));
    // Each word can be in a different text
    CHECK(gui_ui_side_bar_search_match("PROXY ip", texts, ARRAY_LEN(texts)));
    CHECK(!gui_ui_side_bar_search_match("proxy port", texts, ARRAY_LEN(texts)));
    CHECK(!gui_ui_side_bar_search_match("hosts", texts, ARRAY_LEN(texts)));
}

// Collapsed sections draw no tables, searching opens the matching ones only
TEST(search_opens_matches) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    gui_env_frames(&env, 2);
    const int32_t collapsed = ImGui_GetCurrentContext()->Tables.Buf.Size;

    m_string_set(env.gui.ui_state.settings_search, "proxy");
    gui_env_frames(&env, 2);
    const int32_t proxy = ImGui_GetCurrentContext()->Tables.Buf.Size;

    // Nothing matches, and clearing the search leaves the sections as they were
    m_string_set(env.gui.ui_state.settings_search, "nothing matches this");
    gui_env_frames(&env, 2);
    m_string_reset(env.gui.ui_state.settings_search);
    gui_env_frames(&env, 2);
    const bool still_collapsed = !side_bar_network_open;

    gui_env_free(&env);
    CHECK_INT(collapsed, 0);
    CHECK_INT(proxy, 1);
    CHECK(still_collapsed);
}

// Info rows are drawn outside the label column so they wrap at the full width
TEST(info_rows_outside_tables) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    m_string_set(env.gui.ui_state.settings_search, "last refresh:");
    gui_env_frames(&env, 2);
    const int32_t tables = ImGui_GetCurrentContext()->Tables.Buf.Size;
    gui_env_free(&env);
    CHECK_INT(tables, 0);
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

static void hover_text_draw(gui_env_t* env) {
    ImGui_BeginDisabled(true);
    ImGui_ButtonEx("Disabled", (ImVec2){100.0f, 100.0f});
    ImGui_EndDisabled();
    gui_ui_hover_text(&env->gui, "Why it's disabled", NULL, false);
}

static bool side_bar_tooltip_shown(void) {
    const ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        const ImGuiWindow* window = ctx->Windows.Data[i];
        if(strncmp(window->Name, "##Tooltip", 9) == 0 && window->Active) {
            return true;
        }
    }
    return false;
}

TEST(hover_text_when_disabled) {
    gui_env_t env;
    gui_env_init(&env, hover_text_draw);
    gui_env_frame(&env);
    const ImVec2 padding = env.gui.style->WindowPadding;
    ImGuiIO_AddMousePosEvent(env.gui.io, padding.x + 50.0f, padding.y + 50.0f);
    gui_env_frames(&env, 3);
    const bool tooltip = side_bar_tooltip_shown();
    gui_env_free(&env);
    CHECK(tooltip);
}

// Left and right ends of the corner cell, in the middle of its text
static ImVec2 side_bar_compress_left;
static ImVec2 side_bar_compress_right;

static void side_bar_compress_draw(gui_env_t* env) {
    for(size_t i = 0; i < side_bar_images.rows_count; i++) {
        const side_bar_row_t* row = &side_bar_images.rows[i];
        if(row->type == SIDE_BAR_ROW_WIDE &&
           strcmp(row->label, "Compress covers and previews") == 0) {
            row->draw(&env->gui);
        }
    }
    const ImGuiTable* table = ImGui_TableFindByID(ImGui_GetID("###compress"));
    if(table != NULL) {
        const ImGuiTableColumn* corner = &table->Columns.Data[0];
        const float32_t y = table->OuterRect.Min.y + env->gui.style->CellPadding.y +
                            ImGui_GetFontSize() / 2.0f;
        side_bar_compress_left = (ImVec2){corner->WorkMinX + 1.0f, y};
        side_bar_compress_right = (ImVec2){corner->WorkMaxX - 1.0f, y};
    }
}

// The (?) of the compression grid is in its corner, next to the rows and columns it explains
TEST(compress_grid_corner) {
    gui_env_t env;
    gui_env_init(&env, side_bar_compress_draw);
    side_bar_compress_left = side_bar_compress_right = (ImVec2){-1.0f, -1.0f};
    gui_env_frame(&env);
    const bool drawn = side_bar_compress_right.x > side_bar_compress_left.x;
    ImGuiIO_AddMousePosEvent(env.gui.io, side_bar_compress_right.x, side_bar_compress_right.y);
    gui_env_frames(&env, 3);
    const bool right = side_bar_tooltip_shown();
    ImGuiIO_AddMousePosEvent(env.gui.io, side_bar_compress_left.x, side_bar_compress_left.y);
    gui_env_frames(&env, 3);
    const bool left = side_bar_tooltip_shown();
    gui_env_free(&env);
    CHECK(drawn);
    CHECK(right);
    CHECK(!left);
}

// Hovers all over the opened settings, Dear ImGui counts the items sharing the hovered id
TEST(no_id_conflicts) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    app_label_create(env.app);
    app_label_create(env.app);
    env.app->settings->show_remove_btn = true;
    // Tall enough to fit all sections without scrolling
    env.gui.io->DisplaySize.y = 3000.0f;
    side_bar_open_all = true;
    gui_env_frames(&env, 3);

    ImGuiID conflict = 0;
    for(float32_t y = 0.0f; y < env.gui.io->DisplaySize.y && conflict == 0; y += 8.0f) {
        for(float32_t x = 0.0f; x < env.gui.io->DisplaySize.x && conflict == 0; x += 16.0f) {
            ImGuiIO_AddMousePosEvent(env.gui.io, x, y);
            gui_env_frame(&env);
            const ImGuiContext* ctx = ImGui_GetCurrentContext();
            if(ctx->HoveredIdPreviousFrameItemCount > 1) {
                conflict = ctx->HoveredIdPreviousFrame;
            }
        }
    }
    gui_env_free(&env);
    CHECK_INT(conflict, 0);
}

static const side_bar_row_t* side_bar_find_row(
    const side_bar_section_t* section,
    const char* label) {
    for(size_t i = 0; i < section->rows_count; i++) {
        if(section->rows[i].label != NULL && strcmp(section->rows[i].label, label) == 0) {
            return &section->rows[i];
        }
    }
    return NULL;
}

static void side_bar_popups_draw(gui_env_t* env) {
    gui_ui_popups(&env->gui);
}

TEST(downloads_dir_picker) {
    gui_env_t env;
    gui_env_init(&env, side_bar_popups_draw);
    const side_bar_row_t* row = side_bar_find_row(&side_bar_files, "Downloads folder:");
    plat_path_t* const* paths = env.app->settings->downloads_dir;

    // Dropping a folder picks it
    row->action(&env.gui);
    gui_env_frames(&env, 2);
    const bool opened = env.gui.ui_state.file_picker != NULL;
    const bool took = gui_ui_file_picker_drop(&env.gui, plat_path_cstr(env.dir));
    gui_env_frames(&env, 2);
    const bool picked = strcmp(plat_path_cstr(paths[PLAT_OS]), plat_path_cstr(env.dir)) == 0;

    // Cancelling unsets it, like Python
    row->action(&env.gui);
    gui_env_frames(&env, 2);
    gui_env_key(&env, ImGuiKey_Escape);
    const bool unset = plat_path_cstr(paths[PLAT_OS])[0] == '\0';

    gui_env_free(&env);
    CHECK(opened);
    CHECK(took);
    CHECK(picked);
    CHECK(unset);
}

static void side_bar_click(gui_env_t* env, ImVec2 pos) {
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    gui_env_frames(env, 2);
}

TEST(refresh_button) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw);
    gui_env_frames(&env, 2);
    // Nothing to check, so it's done right away
    env.gui.bg_state.refresh_time = 100;
    side_bar_click(&env, (ImVec2){50.0f, 50.0f});
    const uint32_t generation = env.app->refresh.results_generation;
    const timestamp_t refresh_time = env.gui.bg_state.refresh_time;
    // The bar fills up before going away
    const bool filling = env.gui.ui_state.refresh_bar_shown;
    gui_env_frames(&env, 60);
    const bool filled = !env.gui.ui_state.refresh_bar_shown;

    // Clicking the progress bar cancels, and it goes away right after
    env.app->refresh.active = true;
    side_bar_click(&env, (ImVec2){50.0f, 50.0f});
    const bool cancelled = env.app->refresh.failed;
    env.app->refresh.active = false;
    gui_env_frame(&env);
    const bool hidden = !env.gui.ui_state.refresh_bar_shown;

    gui_env_free(&env);
    CHECK_INT(generation, 1);
    CHECK_INT(refresh_time, 0);
    CHECK(filling);
    CHECK(filled);
    CHECK(cancelled);
    CHECK(hidden);
}

static game_id_t side_bar_hovered;

static void side_bar_draw_hovering(gui_env_t* env) {
    env->gui.ui_state.hovered_game = side_bar_hovered;
    side_bar_draw(env);
}

// Shows the cover of the game hovered in the list instead, like Python
TEST(refresh_button_hovered) {
    gui_env_t env;
    gui_env_init(&env, side_bar_draw_hovering);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    side_bar_hovered = app_game_create(env.app, 7)->id;
    gui_env_frames(&env, 2);
    // The image takes the place of the button, so clicking it doesn't refresh
    side_bar_click(&env, (ImVec2){50.0f, 50.0f});
    const bool hovered = env.app->refresh.active || env.app->refresh.results_generation != 0;
    if(env.app->refresh.active) app_refresh_cancel(env.app);
    // With nothing to check, it's done right away
    app_game_delete(env.app, *game_ptr_dict_get(env.app->games, side_bar_hovered));
    side_bar_hovered = 0;
    side_bar_click(&env, (ImVec2){50.0f, 50.0f});
    const uint32_t refreshed = env.app->refresh.results_generation;
    gui_env_free(&env);
    CHECK(!hovered);
    CHECK_INT(refreshed, 1);
}

#if PLAT_OS != PLAT_OS_WINDOWS
TEST(exe_wrappers) {
    gui_env_t env;
    gui_env_init(&env, side_bar_popups_draw);
    plat_path_t* runner = plat_path_dup(env.dir);
    plat_path_join(runner, "Runners/Fake");
    plat_path_mkdir(runner, true);
    plat_path_join(runner, "proton");
    plat_path_write_raw(runner, "", 0);
    plat_path_t* runners = plat_path_dup(env.dir);
    plat_path_join(runners, "Runners");
    m_string_set_cstr(
        *m_string_list_push_back_new(env.app->settings->wine_extra_runners_dirs[PLAT_OS]),
        plat_path_cstr(runners));

    // Opening looks for runners the first time
    const side_bar_row_t* row = side_bar_find_row(&side_bar_files, "Exe wrappers:");
    row->action(&env.gui);
    bool loaded = false;
    for(int32_t i = 0; i < 1000 && !loaded; i++) {
        plat_run_tick();
        gui_env_frame(&env);
        loaded = env.app->wine_loaded;
        plat_time_sleep_ms(1);
    }
    const bool open = gui_ui_popup_is_open(&env.gui, "exe_wrappers");

    // Picking it fills in a prefix for the type
    wine_runner_t* fake = NULL;
    for each(wine_runner_t*, found, wine_runner_array_t, env.app->wine_runners) {
        if(m_string_equal_cstr_p((*found)->name, "Fake")) fake = found;
    }
    m_string_t wrapper;
    m_string_init(wrapper);
    if(fake != NULL) app_wine_wrapper(env.app, fake, game_type[GAME_TYPE_RENPY].name, wrapper);
    m_string_set(env.app->settings->default_launch_wrapper[PLAT_OS][GAME_TYPE_RENPY], wrapper);
    gui_env_frames(&env, 2);
    const char* match = wine_match_runner(env.app->wine_runners, m_string_get_cstr(wrapper));
    m_string_t expected;
    m_string_init_printf(
        expected,
        "env WINEPREFIX=%s/prefixes/RenPy STEAM_COMPAT_DATA_PATH=%s/prefixes/RenPy "
        "STEAM_COMPAT_CLIENT_INSTALL_PATH=%s/.steam/root %s run %%command%%",
        plat_path_cstr(env.dir),
        plat_path_cstr(env.dir),
        getenv("HOME"),
        plat_path_cstr(runner));
    const bool matched = match != NULL && strcmp(match, "Fake") == 0;

    plat_path_free(runner);
    plat_path_free(runners);
    gui_env_free(&env);
    plat_run_tick();
    CHECK(loaded);
    CHECK(open);
    CHECK(fake != NULL);
    CHECK_STR(m_string_get_cstr(wrapper), m_string_get_cstr(expected));
    CHECK(matched);
    m_string_clear(wrapper);
    m_string_clear(expected);
}
#endif

static ImVec2 side_bar_last_min;
static ImVec2 side_bar_last_max;

static void side_bar_downloads_draw(gui_env_t* env) {
    gui_ui_side_bar_downloads(&env->gui);
    side_bar_last_min = ImGui_GetItemRectMin();
    side_bar_last_max = ImGui_GetItemRectMax();
}

static app_download_t* side_bar_download_add(
    gui_env_t* env,
    const char* name,
    app_download_state_t state) {
    plat_path_t* path = plat_path_dup(env->dir);
    plat_path_join(path, name);
    app_download_t* download = app_download_add(env->app, name, name, path, 0, NULL);
    plat_path_free(path);
    download->state = state;
    download->progress = 512;
    download->total = 1024;
    return download;
}

TEST(downloads) {
    gui_env_t env;
    gui_env_init(&env, side_bar_downloads_draw);
    side_bar_download_add(&env, "preparing", APP_DOWNLOAD_PREPARING);
    side_bar_download_add(&env, "downloading", APP_DOWNLOAD_DOWNLOADING);
    side_bar_download_add(&env, "verifying", APP_DOWNLOAD_VERIFYING);
    app_download_t* failed = side_bar_download_add(&env, "failed", APP_DOWNLOAD_STOPPED);
    m_string_set_cstr(failed->error, "Interrupted by user");
    app_download_t* done = side_bar_download_add(&env, "done", APP_DOWNLOAD_STOPPED);
    done->progress = done->total;
    plat_path_t* file = plat_path_dup(env.dir);
    plat_path_join(file, "done");
    plat_path_write_raw(file, "x", 1);
    gui_env_frames(&env, 3);

    // The last item is the delete button of the last one, removing is next to it
    const float32_t y = (side_bar_last_min.y + side_bar_last_max.y) / 2.0f;
    const float32_t spacing = env.gui.style->ItemSpacing.x;
    side_bar_click(&env, (ImVec2){side_bar_last_min.x - spacing - 4.0f, y});
    const bool removed = app_download_find(env.app, "done") == NULL;
    const bool kept_file = plat_path_is_file(file);

    // Deleting the failed one, now last, removes it once its files are gone
    plat_path_set_name(file, "failed");
    plat_path_write_raw(file, "x", 1);
    side_bar_click(
        &env,
        (ImVec2){side_bar_last_max.x - 4.0f, (side_bar_last_min.y + side_bar_last_max.y) / 2.0f});
    bool deleted = false;
    for(int32_t i = 0; i < 2000 && !deleted; i++) {
        plat_run_tick();
        deleted = app_download_find(env.app, "failed") == NULL;
        if(!deleted) plat_time_sleep_ms(5);
    }
    const bool deleted_file = !plat_path_is_file(file);
    gui_env_frames(&env, 2);
    const size_t left = app_download_ptr_array_size(env.app->downloads);

    plat_path_free(file);
    gui_env_free(&env);
    CHECK(removed);
    CHECK(kept_file);
    CHECK(deleted);
    CHECK(deleted_file);
    CHECK_INT(left, 3);
}
