#define TEST_SUITE "gui_images"
#include "gui_env.h"

typedef struct {
    game_t* game;
    bool draw;
    bool visible;
} images_env_t;

static void images_env_draw(gui_env_t* env) {
    images_env_t* t = env->ctx;
    if(t->draw) {
        t->visible = gui_ui_game_image(&env->gui, t->game, (ImVec2){200.0f, 100.0f}, 0.0f, 0);
    }
}

static void images_env_init(gui_env_t* env, images_env_t* t) {
    gui_env_init(env, images_env_draw);
    env->ctx = t;
    *t = (images_env_t){.draw = true};
    for(int32_t i = 0; i < 5000 && !env->app->images_loaded; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    t->game = app_game_create(env->app, 1);
}

static void images_env_set_cover(gui_env_t* env, images_env_t* t, const char* sample) {
    char path_str[512];
    snprintf(path_str, sizeof(path_str), "%s/%s", TEST_IMAGES_DIR, sample);
    plat_path_t* path = plat_path_init(path_str);
    m_bstring_t data;
    m_bstring_init(data);
    plat_path_read_bytes(path, data);
    app_game_set_cover(
        env->app,
        t->game,
        m_bstring_view(data, 0, m_bstring_size(data)),
        m_bstring_size(data));
    m_bstring_clear(data);
    plat_path_free(path);
}

// Frames until the image is done loading, or a while
static gui_image_status_t images_env_settle(gui_env_t* env, images_env_t* t) {
    gui_image_status_t status = GUI_IMAGE_LOADING;
    for(int32_t i = 0; i < 2000; i++) {
        gui_env_frame(env);
        gui_images_tick(&env->gui);
        plat_run_tick();
        status = gui_images_use(&env->gui, t->game->id, NULL);
        if(status != GUI_IMAGE_LOADING) break;
        plat_time_sleep_ms(1);
    }
    return status;
}

TEST(load) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    images_env_set_cover(&env, &t, "sample.png");
    const gui_image_status_t status = images_env_settle(&env, &t);
    ImVec2 size = {};
    const bool texture = gui_images_texture(&env.gui, t.game->id, &size) != NULL;
    gui_env_free(&env);
    CHECK_INT(status, GUI_IMAGE_READY);
    CHECK(texture);
    CHECK(size.x > 0.0f && size.y > 0.0f);
    CHECK(t.visible);
}

TEST(missing_and_invalid) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    const gui_image_status_t missing = images_env_settle(&env, &t);

    app_game_set_cover(env.app, t.game, "not an image", 12);
    const gui_image_status_t invalid = images_env_settle(&env, &t);
    const char* error = NULL;
    gui_images_use(&env.gui, t.game->id, &error);
    const bool has_error = error != NULL && error[0] != '\0';

    // Replaced, so it's loaded again
    images_env_set_cover(&env, &t, "sample.webp");
    const gui_image_status_t replaced = images_env_settle(&env, &t);

    gui_env_free(&env);
    CHECK_INT(missing, GUI_IMAGE_MISSING);
    CHECK_INT(invalid, GUI_IMAGE_ERROR);
    CHECK(has_error);
    CHECK_INT(replaced, GUI_IMAGE_READY);
}

TEST(unload_offscreen) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    images_env_set_cover(&env, &t, "rgbrgb.gif");
    images_env_settle(&env, &t);

    // Not drawn for a frame
    env.app->settings->unload_offscreen_images = false;
    t.draw = false;
    gui_env_frame(&env);
    gui_images_tick(&env.gui);
    ImVec2 size;
    const bool kept = gui_images_texture(&env.gui, t.game->id, &size) != NULL;
    env.app->settings->unload_offscreen_images = true;
    gui_env_frame(&env);
    gui_images_tick(&env.gui);
    const bool unloaded = gui_images_texture(&env.gui, t.game->id, &size) == NULL;

    // Back when drawn again
    t.draw = true;
    const gui_image_status_t reloaded = images_env_settle(&env, &t);

    gui_env_free(&env);
    CHECK(kept);
    CHECK(unloaded);
    CHECK_INT(reloaded, GUI_IMAGE_READY);
}

TEST(crop) {
    ImVec2 min;
    ImVec2 max;
    ImVec2 uv_min;
    ImVec2 uv_max;
    // Wider image, cropped at the sides
    min = (ImVec2){0.0f, 0.0f};
    max = (ImVec2){100.0f, 100.0f};
    gui_ui_image_crop(
        (ImVec2){200.0f, 100.0f},
        (ImVec2){100.0f, 100.0f},
        false,
        &min,
        &max,
        &uv_min,
        &uv_max);
    CHECK(uv_min.x == 0.25f && uv_max.x == 0.75f && uv_min.y == 0.0f && uv_max.y == 1.0f);
    // Taller image, cropped at the top and bottom
    gui_ui_image_crop(
        (ImVec2){100.0f, 400.0f},
        (ImVec2){100.0f, 200.0f},
        false,
        &min,
        &max,
        &uv_min,
        &uv_max);
    CHECK(uv_min.y == 0.25f && uv_max.y == 0.75f && uv_min.x == 0.0f && uv_max.x == 1.0f);
    // Fit shrinks the rect instead
    gui_ui_image_crop(
        (ImVec2){200.0f, 100.0f},
        (ImVec2){100.0f, 100.0f},
        true,
        &min,
        &max,
        &uv_min,
        &uv_max);
    CHECK(uv_min.x == 0.0f && uv_max.x == 1.0f && min.y == 25.0f && max.y == 75.0f);
    min = (ImVec2){0.0f, 0.0f};
    max = (ImVec2){100.0f, 100.0f};
    gui_ui_image_crop(
        (ImVec2){50.0f, 100.0f},
        (ImVec2){100.0f, 100.0f},
        true,
        &min,
        &max,
        &uv_min,
        &uv_max);
    CHECK(min.x == 25.0f && max.x == 75.0f && min.y == 0.0f && max.y == 100.0f);
}
