#define TEST_SUITE "game_info"
#include "gui_env.h"

#include <dcimgui/dcimgui_internal.h>
#include <SDL3_image/SDL_image.h>

static void game_info_draw(gui_env_t* env) {
    gui_ui_popups(&env->gui);
}

static game_t* game_info_game(gui_env_t* env, game_id_t id, const char* name) {
    game_t* game = app_game_create(env->app, id);
    m_string_set(game->name, name);
    return game;
}

static const char* game_info_title(gui_env_t* env) {
    if(gui_popup_ptr_list_empty_p(env->gui.ui_state.popups)) return "";
    return m_string_get_cstr((*gui_popup_ptr_list_front(env->gui.ui_state.popups))->label);
}

TEST(carousel) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_ptr_array_push_back(shown, game_info_game(&env, 1, "First"));
    game_ptr_array_push_back(shown, game_info_game(&env, 2, "Second"));
    game_ptr_array_push_back(shown, game_info_game(&env, 3, "Third"));

    gui_ui_game_info_open(&env.gui, *game_ptr_array_get(shown, 0), shown);
    gui_env_frames(&env, 3);
    const bool first = strncmp(game_info_title(&env), "First###", 8) == 0;
    gui_env_key(&env, ImGuiKey_RightArrow);
    const bool second = strncmp(game_info_title(&env), "Second###", 9) == 0;
    gui_env_key(&env, ImGuiKey_LeftArrow);
    gui_env_key(&env, ImGuiKey_LeftArrow);
    const bool wrapped = strncmp(game_info_title(&env), "Third###", 8) == 0;
    // Same popup the whole time
    const size_t popups = gui_popup_ptr_list_size(env.gui.ui_state.popups);

    // Closes once its game is gone
    app_game_delete(env.app, *game_ptr_array_get(shown, 2));
    gui_env_frames(&env, 2);
    const bool closed = gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(first);
    CHECK(second);
    CHECK(wrapped);
    CHECK_INT(popups, 1);
    CHECK(closed);
}

static ImVec2 game_info_window_size(gui_env_t* env) {
    ImGuiWindow* window = ImGui_FindWindowByName(game_info_title(env));
    return window != NULL ? window->Size : (ImVec2){0.0f, 0.0f};
}

// Same size for every game like Python, with or without a scrollbar, so the carousel doesn't
// shift things around
TEST(same_size) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_ptr_array_push_back(shown, game_info_game(&env, 1, "Short"));
    game_t* tall = game_info_game(&env, 2, "Tall");
    for(int32_t i = 0; i < 100; i++) {
        m_string_cat_cstr(tall->changelog, "Line\n");
    }
    game_ptr_array_push_back(shown, tall);

    gui_ui_game_info_open(&env.gui, *game_ptr_array_get(shown, 0), shown);
    gui_env_frames(&env, 3);
    const ImVec2 short_size = game_info_window_size(&env);
    gui_env_key(&env, ImGuiKey_RightArrow);
    gui_env_frames(&env, 2);
    const ImVec2 tall_size = game_info_window_size(&env);
    const float32_t expected = env.gui.io->DisplaySize.y * 0.9f;

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(short_size.y == expected);
    CHECK(tall_size.y == expected);
    CHECK(short_size.x > 0.0f);
    CHECK(short_size.x == tall_size.x);
}

typedef struct {
    float32_t table_height;
    // Of what's drawn in the left column and where it ends
    float32_t left_content_max_x;
    float32_t left_max_x;
} game_info_exes_t;

// Of the details table, with count executables at path and labels count labels
static game_info_exes_t game_info_exes(size_t count, const char* path, size_t labels) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    game_t* game = game_info_game(&env, 1, "Game");
    for(size_t i = 0; i < count; i++) {
        m_string_t executable;
        m_string_init_set_cstr(executable, path);
        m_string_list_push_back(game->executables, executable);
        m_string_clear(executable);
    }
    for(size_t i = 0; i < labels; i++) {
        app_game_label_add(env.app, game, app_label_create(env.app));
    }
    gui_ui_game_info_open(&env.gui, game, NULL);
    gui_env_frames(&env, 3);
    game_info_exes_t result = {-1.0f, -1.0f, -1.0f};
    ImGuiWindow* window = ImGui_FindWindowByName(game_info_title(&env));
    const ImGuiTable* table = NULL;
    if(window != NULL) {
        // Drawn inside the game's id
        const ImGuiID game_id = ImGui_GetIDWithSeed((int)game->id, window->ID);
        table = ImGui_TableFindByID(ImGui_GetIDWithSeedStr("###details", NULL, game_id));
    }
    if(table != NULL) {
        result.table_height = table->OuterRect.Max.y - table->OuterRect.Min.y;
        result.left_content_max_x = table->Columns.Data[0].ContentMaxXUnfrozen;
        result.left_max_x = table->Columns.Data[0].WorkMaxX;
    }
    gui_env_free(&env);
    return result;
}

// Executables go below the labels with the full width like Python, next to them long paths wrap
// in their column instead of being cut off by it
TEST(executables_full_width) {
    const game_info_exes_t one = game_info_exes(1, "/a/game.sh", 0);
    const game_info_exes_t many = game_info_exes(8, "/a/game.sh", 0);
    m_string_t path;
    m_string_init(path);
    for(int32_t i = 0; i < 40; i++) {
        m_string_cat_cstr(path, "/some_folder");
    }
    // With a part too long for a line on its own
    m_string_cat_cstr(path, "/");
    for(int32_t i = 0; i < 20; i++) {
        m_string_cat_cstr(path, "long_name_");
    }
    m_string_cat_cstr(path, ".sh");
    const game_info_exes_t beside = game_info_exes(1, m_string_get_cstr(path), 40);
    m_string_clear(path);
    CHECK(one.table_height > 0.0f);
    // The table ends next to the labels, the rest are below it
    CHECK_FLOAT(many.table_height, one.table_height);
    // Still in the table next to the lines of labels
    CHECK(beside.table_height > one.table_height);
    CHECK(beside.left_max_x > 0.0f);
    CHECK(beside.left_content_max_x <= beside.left_max_x);
}

// Every tab with all kinds of data, hovering everything finds no two items with the same id
static void game_info_sweep(bool custom) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    env.gui.io->DisplaySize = (ImVec2){1600.0f, 2400.0f};
    game_t* game = game_info_game(&env, 1, "Game");
    m_string_set(game->version, "1.0");
    m_string_set(game->changelog, "Changes");
    m_string_set(game->description, "About");
    m_string_set(game->notes, "Notes\nMore");
    m_string_list_push_back(game->executables, M_STRING_CTE("/a/game.sh"));
    m_string_list_push_back(game->executables, M_STRING_CTE("/b/game.sh"));
    m_bitset_set_at(game->tags, GAME_TAG_2DCG, true);
    m_bitset_set_at(game->tags, GAME_TAG_3DCG, true);
    m_string_list_push_back(game->unknown_tags, M_STRING_CTE("new"));
    app_game_label_add(env.app, game, app_label_create(env.app));
    app_game_label_add(env.app, game, app_label_create(env.app));
    for(int32_t i = 0; i < 2; i++) {
        game_download_t download;
        game_download_init(download);
        m_string_set(download->text, "Win");
        for(int32_t j = 0; j < 2; j++) {
            game_download_link_t link;
            game_download_link_init(link);
            m_string_set(link->label, "Mirror");
            // Masked links too, which open the thread
            m_string_set(
                link->url,
                j == 0 ? "https://f95zone.to/x" : "//a[@href='https://f95zone.to/dl/1']");
            game_download_link_list_push_back_move(download->links, &link);
        }
        game_download_list_push_back_move(game->downloads, &download);

        game_review_t review;
        game_review_init(review);
        m_string_set(review->user, "User");
        m_string_set(review->message, "Good");
        review->score = 4.0f;
        game_review_list_push_back_move(game->reviews, &review);
    }
    app_game_add_timeline_event(env.app, game, GAME_TIMELINE_EVENT_LAUNCHED, NULL);
    app_game_add_timeline_event(env.app, game, GAME_TIMELINE_EVENT_LAUNCHED, NULL);
    if(custom) {
        app_game_make_custom(env.app, game);
    }
    gui_ui_game_info_open(&env.gui, game, NULL);
    gui_env_frames(&env, 3);

    ImGuiContext* ctx = ImGui_GetCurrentContext();
    ImGuiTabBar* tab_bar = &ctx->TabBars.Buf.Data[0];
    const int32_t tabs = tab_bar->Tabs.Size;
    ImGuiID conflict = 0;
    int32_t selected = 0;
    int32_t hovered = 0;
    for(int32_t tab = 0; tab < tabs && conflict == 0; tab++) {
        const ImGuiID tab_id = tab_bar->Tabs.Data[tab].ID;
        tab_bar->NextSelectedTabId = tab_id;
        gui_env_frames(&env, 3);
        selected += tab_bar->SelectedTabId == tab_id;
        for(float32_t y = 0.0f; y < env.gui.io->DisplaySize.y && conflict == 0; y += 12.0f) {
            for(float32_t x = 0.0f; x < env.gui.io->DisplaySize.x && conflict == 0; x += 24.0f) {
                ImGuiIO_AddMousePosEvent(env.gui.io, x, y);
                gui_env_frame(&env);
                hovered += ctx->HoveredIdPreviousFrame != 0;
                if(ctx->HoveredIdPreviousFrameItemCount > 1) {
                    conflict = ctx->HoveredIdPreviousFrame;
                }
            }
        }
    }
    const bool open = !gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);
    gui_env_free(&env);
    // Custom games have no downloads and reviews
    CHECK_INT(tabs, custom ? 6 : 8);
    CHECK_INT(selected, tabs);
    CHECK(hovered > 100);
    CHECK(open);
    CHECK_INT(conflict, 0);
}

TEST(no_id_conflicts) {
    game_info_sweep(false);
}

TEST(no_id_conflicts_custom) {
    game_info_sweep(true);
}

// Right clicking the tab of the game opens the menu to move it to another one
TEST(tab_context_menu) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    game_t* game = game_info_game(&env, 1, "Game");
    tab_ptr tab = app_tab_create(env.app);
    const ImColor4 color = {1.0f, 0.0f, 1.0f, 1.0f};
    tab->color = color;
    app_games_move_to_tab(env.app, &game, 1, tab);
    gui_ui_game_info_open(&env.gui, game, NULL);
    gui_env_frames(&env, 3);

    // Found by its color, drawn only by the tab widget
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    const ImU32 col = ImGui_GetColorU32ImVec4(color);
    const ImVector_ImDrawVert* vtx = &ctx->OpenPopupStack.Data[0].Window->DrawList->VtxBuffer;
    ImVec2 min = {FLT_MAX, FLT_MAX};
    ImVec2 max = {-FLT_MAX, -FLT_MAX};
    for(int32_t i = 0; i < vtx->Size; i++) {
        if(vtx->Data[i].col != col) continue;
        min = (ImVec2){MIN(min.x, vtx->Data[i].pos.x), MIN(min.y, vtx->Data[i].pos.y)};
        max = (ImVec2){MAX(max.x, vtx->Data[i].pos.x), MAX(max.y, vtx->Data[i].pos.y)};
    }
    const bool found = min.x < max.x;
    ImGuiIO_AddMousePosEvent(env.gui.io, (min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f);
    gui_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, ImGuiMouseButton_Right, true);
    gui_env_frame(&env);
    ImGuiIO_AddMouseButtonEvent(env.gui.io, ImGuiMouseButton_Right, false);
    gui_env_frames(&env, 2);
    const int32_t open = ctx->OpenPopupStack.Size;
    gui_env_free(&env);
    CHECK(found);
    CHECK_INT(open, 2);
}

static void game_info_previews(
    gui_env_t* env,
    game_t* game,
    const char* const* samples,
    size_t count) {
    for(size_t i = 0; i < count; i++) {
        char url[64];
        snprintf(url, sizeof(url), "https://example.com/%d/%zu.png", game->id, i);
        m_string_list_push_back_new(game->previews_urls);
        m_string_set_cstr(*m_string_list_back(game->previews_urls), url);
        char path_str[512];
        snprintf(path_str, sizeof(path_str), "%s/%s", TEST_IMAGES_DIR, samples[i]);
        plat_path_t* path = plat_path_init(path_str);
        m_bstring_t data;
        m_bstring_init(data);
        plat_path_read_bytes(path, data);
        images_preview_save(
            env->app->images_dir,
            game->id,
            url,
            m_bstring_view(data, 0, m_bstring_size(data)),
            m_bstring_size(data),
            NULL);
        m_bstring_clear(data);
        plat_path_free(path);
    }
}

// Frames until the previews of the game are on the gpu, or a while
static bool game_info_previews_ready(gui_env_t* env, game_id_t id, size_t count) {
    for(int32_t i = 0; i < 2000; i++) {
        gui_env_frame(env);
        gui_images_tick(&env->gui);
        plat_run_tick();
        size_t ready = 0;
        for(size_t j = 0; j < count; j++) {
            ImVec2 size;
            ready += gui_images_texture_preview(&env->gui, id, j, &size, NULL) != NULL;
        }
        if(ready == count) return true;
        plat_time_sleep_ms(1);
    }
    return false;
}

static ImGuiWindow* game_info_gallery(void) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        ImGuiWindow* window = ctx->Windows.Data[i];
        if(strstr(window->Name, "game_previews_gallery") != NULL && window->Active) return window;
    }
    return NULL;
}

static void game_info_drag(gui_env_t* env, ImVec2 from, ImVec2 to) {
    ImGuiIO_AddMousePosEvent(env->gui.io, from.x, from.y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
    for(int32_t i = 1; i <= 4; i++) {
        const float32_t t = (float32_t)i / 4.0f;
        ImGuiIO_AddMousePosEvent(
            env->gui.io,
            from.x + (to.x - from.x) * t,
            from.y + (to.y - from.y) * t);
        gui_env_frame(env);
    }
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    gui_env_frames(env, 2);
}

TEST(previews) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->previews_enabled = true;
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_t* game = game_info_game(&env, 1, "With previews");
    const char* const samples[] = {"sample.png", "sample.jpg"};
    game_info_previews(&env, game, samples, ARRAY_LEN(samples));
    game_ptr_array_push_back(shown, game);
    game_ptr_array_push_back(shown, game_info_game(&env, 2, "Without"));

    gui_ui_game_info_open(&env.gui, game, shown);
    const bool ready = game_info_previews_ready(&env, 1, ARRAY_LEN(samples));

    // Dragging the gallery's scrollbar down makes it taller
    const int32_t height = env.app->settings->previews_height;
    ImGuiWindow* gallery = game_info_gallery();
    ImVec2 from = {0.0f, 0.0f};
    if(gallery != NULL) {
        from = (ImVec2){
            gallery->Pos.x + gallery->Size.x / 2.0f,
            gallery->Pos.y + gallery->Size.y - env.gui.style->ScrollbarSize / 2.0f};
    }
    game_info_drag(&env, from, (ImVec2){from.x, from.y + 50.0f});
    const int32_t resized = env.app->settings->previews_height;
    // Dragging the previews themselves doesn't
    game_info_drag(
        &env,
        (ImVec2){from.x, from.y - 40.0f},
        (ImVec2){from.x - 100.0f, from.y - 40.0f});
    const int32_t dragged = env.app->settings->previews_height;

    // Unloaded once the carousel moves on, like Python
    gui_env_key(&env, ImGuiKey_RightArrow);
    // Ticked after each frame in the app
    for(int32_t i = 0; i < 2; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
    }
    const bool unloaded = app_game_previews(env.app, 1) == NULL;
    ImVec2 size;
    const bool forgotten = gui_images_texture_preview(&env.gui, 1, 0, &size, NULL) == NULL;

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(ready);
    CHECK(gallery != NULL);
    CHECK_INT(resized, height + 50);
    CHECK_INT(dragged, resized);
    CHECK(unloaded);
    CHECK(forgotten);
}

// Size of the preview once it's loaded from the current file at its index, or a while
static ImVec2 game_info_preview_size(gui_env_t* env, game_id_t id, size_t index, ImVec2 want) {
    ImVec2 size = {};
    for(int32_t i = 0; i < 2000; i++) {
        gui_env_frame(env);
        gui_images_tick(&env->gui);
        plat_run_tick();
        if(gui_images_texture_preview(&env->gui, id, index, &size, NULL) != NULL &&
           size.x == want.x && size.y == want.y) {
            break;
        }
        plat_time_sleep_ms(1);
    }
    return size;
}

// Frames until the preview is loaded or not, or a while
static bool game_info_preview_wait(gui_env_t* env, game_id_t id, size_t index, bool loaded) {
    for(int32_t i = 0; i < 2000; i++) {
        gui_env_frame(env);
        gui_images_tick(&env->gui);
        plat_run_tick();
        ImVec2 size;
        if((gui_images_texture_preview(&env->gui, id, index, &size, NULL) != NULL) == loaded) {
            return true;
        }
        plat_time_sleep_ms(1);
    }
    return false;
}

static bool game_info_preview_loaded(gui_env_t* env, game_id_t id, size_t index) {
    ImVec2 size;
    return gui_images_texture_preview(&env->gui, id, index, &size, NULL) != NULL;
}

// Opens the popup on a game with more previews than fit in the gallery, the last is index 11
static game_t* game_info_many_previews(gui_env_t* env, game_ptr_array_t shown) {
    env->app->settings->previews_enabled = true;
    game_t* game = game_info_game(env, 1, "With previews");
    const char* samples[12];
    for(size_t i = 0; i < ARRAY_LEN(samples); i++) {
        samples[i] = "sample.jpg";
    }
    game_info_previews(env, game, samples, ARRAY_LEN(samples));
    game_ptr_array_push_back(shown, game);
    game_ptr_array_push_back(shown, game_info_game(env, 2, "Without"));
    gui_ui_game_info_open(&env->gui, game, shown);
    return game;
}

// Loaded once scrolled to in the gallery, and kept even if offscreen ones are unloaded, so it
// doesn't change size as they load again. Closing the popup unloads them.
TEST(previews_shown) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->unload_offscreen_images = true;
    env.app->settings->preload_nearby_images = false;
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_info_many_previews(&env, shown);
    const bool first = game_info_preview_wait(&env, 1, 0, true);
    // Long enough for the ones shown to load and make room for more
    for(int32_t i = 0; i < 200; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    const bool last_waits = !game_info_preview_loaded(&env, 1, 11);

    ImGuiWindow* gallery = game_info_gallery();
    if(gallery != NULL) {
        ImGui_SetScrollXImGuiWindowPtr(gallery, gallery->ScrollMax.x);
    }
    const bool last_shown = game_info_preview_wait(&env, 1, 11, true);
    const bool first_kept = game_info_preview_loaded(&env, 1, 0);

    gui_env_key(&env, ImGuiKey_RightArrow);
    for(int32_t i = 0; i < 2; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
    }
    const bool closed = !game_info_preview_loaded(&env, 1, 0) &&
                        !game_info_preview_loaded(&env, 1, 11);

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(first);
    CHECK(last_waits);
    CHECK(gallery != NULL);
    CHECK(last_shown);
    CHECK(first_kept);
    CHECK(closed);
}

// A preview of a size, saved like a downloaded one
static bool game_info_preview_sized(gui_env_t* env, game_t* game, int32_t w, int32_t h) {
    char url[64];
    snprintf(
        url,
        sizeof(url),
        "https://example.com/%d/%zu.png",
        game->id,
        m_string_list_size(game->previews_urls));
    m_string_list_push_back_new(game->previews_urls);
    m_string_set_cstr(*m_string_list_back(game->previews_urls), url);
    plat_path_t* path = plat_path_dup(env->dir);
    plat_path_join(path, "sized.png");
    SDL_Surface* surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(surface, NULL, 0xFF808080);
    bool saved = IMG_SavePNG(surface, plat_path_cstr(path));
    SDL_DestroySurface(surface);
    m_bstring_t data;
    m_bstring_init(data);
    saved = saved && plat_path_read_bytes(path, data);
    images_preview_save(
        env->app->images_dir,
        game->id,
        url,
        m_bstring_view(data, 0, m_bstring_size(data)),
        m_bstring_size(data),
        NULL);
    m_bstring_clear(data);
    plat_path_free(path);
    return saved;
}

// Wider than 16:9 takes the width of 16:9, narrower ones keep theirs
TEST(previews_wide_capped) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->previews_enabled = true;
    game_t* game = game_info_game(&env, 1, "Wide");
    const bool saved = game_info_preview_sized(&env, game, 320, 90) &&
                       game_info_preview_sized(&env, game, 90, 160);
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_ptr_array_push_back(shown, game);
    gui_ui_game_info_open(&env.gui, game, shown);
    const bool loaded = game_info_preview_wait(&env, 1, 0, true) &&
                        game_info_preview_wait(&env, 1, 1, true);
    gui_env_frames(&env, 2);
    ImGuiWindow* gallery = game_info_gallery();
    const float32_t height = env.app->settings->previews_height *
                             env.app->settings->interface_scaling;
    const float32_t expected = height * 16.0f / 9.0f + env.gui.style->ItemSpacing.x +
                               height * 90.0f / 160.0f;
    const float32_t width = gallery != NULL ? gallery->ContentSize.x : 0.0f;
    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(saved);
    CHECK(loaded);
    CHECK(gallery != NULL);
    CHECK(fabsf(width - expected) < 1.0f);
}

// Up to a screen away with preload nearby, like covers
TEST(previews_nearby) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->preload_nearby_images = true;
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_info_many_previews(&env, shown);
    const bool last = game_info_preview_wait(&env, 1, 11, true);
    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(last);
}

// The viewer loads the ones before and after it with preload nearby, even when the gallery doesn't
TEST(viewer_preload) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->previews_enabled = true;
    env.app->settings->preload_nearby_images = true;
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_t* game = game_info_game(&env, 1, "With previews");
    // More than a screen past the gallery
    const char* samples[40];
    for(size_t i = 0; i < ARRAY_LEN(samples); i++) {
        samples[i] = "sample.jpg";
    }
    const size_t last = ARRAY_LEN(samples) - 1;
    game_info_previews(&env, game, samples, ARRAY_LEN(samples));
    game_ptr_array_push_back(shown, game);
    gui_ui_game_info_open(&env.gui, game, shown);
    const bool first = game_info_preview_wait(&env, 1, 0, true);
    for(int32_t i = 0; i < 200; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    const bool last_waits = !game_info_preview_loaded(&env, 1, last);

    // On the cover, the last preview is before it
    const ImVec2 center = {env.gui.io->DisplaySize.x / 2.0f, env.gui.io->DisplaySize.y / 2.0f};
    ImGuiIO_AddMousePosEvent(env.gui.io, center.x, center.y);
    gui_env_key(&env, ImGuiKey_Space);
    const bool opened = env.gui.ui_state.viewer_open && env.gui.ui_state.viewer_index == 0;
    const bool last_preloaded = game_info_preview_wait(&env, 1, last, true);

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(first);
    CHECK(last_waits);
    CHECK(opened);
    CHECK(last_preloaded);
}

// A refresh changing the urls while it's open loads them again, ones at another index too
TEST(previews_refreshed) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->previews_enabled = true;
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_t* game = game_info_game(&env, 1, "With previews");
    const char* const samples[] = {"sample.png", "grey8.png"};
    game_info_previews(&env, game, samples, ARRAY_LEN(samples));
    game_ptr_array_push_back(shown, game);
    gui_ui_game_info_open(&env.gui, game, shown);
    const bool ready = game_info_previews_ready(&env, 1, ARRAY_LEN(samples));

    m_string_swap(
        *m_string_list_front(game->previews_urls),
        *m_string_list_back(game->previews_urls));
    const ImVec2 first = game_info_preview_size(&env, 1, 0, (ImVec2){256.0f, 1.0f});
    const ImVec2 second = game_info_preview_size(&env, 1, 1, (ImVec2){23.0f, 42.0f});

    // None left
    m_string_list_reset(game->previews_urls);
    for(int32_t i = 0; i < 2; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
    }
    const bool unloaded = app_game_previews(env.app, 1) == NULL &&
                          !game_info_preview_loaded(&env, 1, 0);

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(ready);
    CHECK(first.x == 256.0f && first.y == 1.0f);
    CHECK(second.x == 23.0f && second.y == 42.0f);
    CHECK(unloaded);
}

static int32_t game_info_count_color(ImU32 col) {
    ImGuiContext* ctx = ImGui_GetCurrentContext();
    int32_t count = 0;
    for(int32_t i = 0; i < ctx->Windows.Size; i++) {
        const ImGuiWindow* window = ctx->Windows.Data[i];
        if(!window->Active) continue;
        for(int32_t j = 0; j < window->DrawList->VtxBuffer.Size; j++) {
            count += window->DrawList->VtxBuffer.Data[j].col == col;
        }
    }
    return count;
}

// The spinner shows next to the previews downloading
TEST(previews_spinner) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->previews_enabled = true;
    game_t* game = game_info_game(&env, 1, "With previews");
    const char* const samples[] = {"sample.png"};
    game_info_previews(&env, game, samples, ARRAY_LEN(samples));
    gui_ui_game_info_open(&env.gui, game, NULL);
    game_info_previews_ready(&env, 1, ARRAY_LEN(samples));
    gui_env_frame(&env);
    const ImU32 accent = ImGui_GetColorU32(ImGuiCol_ButtonHovered);
    const int32_t idle = game_info_count_color(accent);

    app_previews_t* previews = (app_previews_t*)app_game_previews(env.app, 1);
    const bool loaded = previews != NULL;
    int32_t downloading = idle;
    if(loaded) {
        previews->loading = true;
        env.app->images_previews_downloads = 1;
        gui_env_frame(&env);
        downloading = game_info_count_color(accent);
        env.app->images_previews_downloads = 0;
        previews->loading = false;
    }

    gui_env_free(&env);
    CHECK(loaded);
    CHECK(downloading > idle);
}

static void game_info_click(gui_env_t* env, ImVec2 pos) {
    ImGuiIO_AddMousePosEvent(env->gui.io, pos.x, pos.y);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, true);
    gui_env_frame(env);
    ImGuiIO_AddMouseButtonEvent(env->gui.io, 0, false);
    gui_env_frames(env, 2);
}

static void game_info_wheel(gui_env_t* env, float32_t x, float32_t y) {
    ImGuiIO_AddMouseWheelEvent(env->gui.io, x, y);
    gui_env_frames(env, 2);
}

TEST(viewer) {
    gui_env_t env;
    gui_env_init(&env, game_info_draw);
    for(int32_t i = 0; i < 5000 && !env.app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    env.app->settings->previews_enabled = true;
    game_ptr_array_t shown;
    game_ptr_array_init(shown);
    game_t* game = game_info_game(&env, 1, "First");
    const char* const samples[] = {"sample.png", "sample.jpg"};
    game_info_previews(&env, game, samples, ARRAY_LEN(samples));
    game_ptr_array_push_back(shown, game);
    game_ptr_array_push_back(shown, game_info_game(&env, 2, "Second"));
    gui_ui_game_info_open(&env.gui, game, shown);
    game_info_previews_ready(&env, 1, ARRAY_LEN(samples));
    const ImVec2 center = {env.gui.io->DisplaySize.x / 2.0f, env.gui.io->DisplaySize.y / 2.0f};
    ImGuiIO_AddMousePosEvent(env.gui.io, center.x, center.y);

    // Space opens the cover, the arrow keys go through the cover and previews, not the carousel
    gui_env_key(&env, ImGuiKey_Space);
    const bool opened = env.gui.ui_state.viewer_open && env.gui.ui_state.viewer_index == 0;
    gui_env_key(&env, ImGuiKey_RightArrow);
    const size_t next = env.gui.ui_state.viewer_index;
    gui_env_key(&env, ImGuiKey_LeftArrow);
    gui_env_key(&env, ImGuiKey_LeftArrow);
    const size_t wrapped = env.gui.ui_state.viewer_index;
    const bool same_game = strncmp(game_info_title(&env), "First###", 8) == 0;

    // Scrolling sideways goes through them too, up and down zooms
    game_info_wheel(&env, -1.0f, 0.0f);
    const size_t scrolled = env.gui.ui_state.viewer_index;
    game_info_wheel(&env, 0.0f, 1.0f);
    const float32_t zoom = env.gui.ui_state.viewer_zoom;

    // Each notch is another one, even right after each other
    env.gui.window_state.wheel_fractional = false;
    for(int32_t i = 0; i < 2; i++) {
        game_info_wheel(&env, -1.0f, 0.0f);
    }
    const size_t notches = env.gui.ui_state.viewer_index;
    // Touchpads go once for a whole swipe of many small scrolls, until they stop for a moment
    env.gui.window_state.wheel_fractional = true;
    for(int32_t i = 0; i < 5; i++) {
        game_info_wheel(&env, -0.3f, 0.0f);
    }
    const size_t swiped = env.gui.ui_state.viewer_index;
    // Longer than the pause that ends a swipe
    plat_time_sleep_ms(200);
    game_info_wheel(&env, -0.3f, 0.0f);
    const size_t swiped_again = env.gui.ui_state.viewer_index;

    // Escape only closes the viewer
    gui_env_key(&env, ImGuiKey_Escape);
    const bool escaped = !env.gui.ui_state.viewer_open &&
                         !gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);

    // Clicking the cover opens it, clicking the arrows goes through them, clicking the image
    // closes only the viewer
    ImGuiWindow* window = ImGui_FindWindowByName(game_info_title(&env));
    const ImVec2 cover = {
        window->ContentRegionRect.Min.x + env.gui.style->ScrollbarSize + 50.0f,
        window->ContentRegionRect.Min.y + 50.0f};
    game_info_click(&env, cover);
    const bool clicked_open = env.gui.ui_state.viewer_open && env.gui.ui_state.viewer_index == 0;
    const ImVec2 arrow_size = ImGui_CalcTextSize(mdi_arrow_right_drop_circle);
    game_info_click(
        &env,
        (ImVec2){
            env.gui.io->DisplaySize.x - 20.0f - arrow_size.x / 2.0f,
            env.gui.io->DisplaySize.y / 2.0f});
    const size_t arrow = env.gui.ui_state.viewer_index;
    const bool arrow_kept = env.gui.ui_state.viewer_open;
    // Outside of the info popup, which mustn't take it as a click outside of it
    game_info_click(&env, (ImVec2){100.0f, 100.0f});
    const bool clicked_closed = !env.gui.ui_state.viewer_open &&
                                !gui_popup_ptr_list_empty_p(env.gui.ui_state.popups);

    game_ptr_array_clear(shown);
    gui_env_free(&env);
    CHECK(opened);
    CHECK_INT(next, 1);
    CHECK_INT(wrapped, 2);
    CHECK(same_game);
    CHECK_INT(scrolled, 0);
    CHECK(zoom > 1.0f);
    CHECK_INT(notches, 2);
    CHECK_INT(swiped, 0);
    CHECK_INT(swiped_again, 1);
    CHECK(escaped);
    CHECK(clicked_open);
    CHECK_INT(arrow, 1);
    CHECK(arrow_kept);
    CHECK(clicked_closed);
}
