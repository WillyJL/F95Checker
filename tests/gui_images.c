#define TEST_SUITE "gui_images"
#include "gui_env.h"

#include "gui/_images.h"
#include "images/decode.h"

#include <basis/basisu/zstd/zstd.h>
#include <SDL3_image/SDL_image.h>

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
    // The texture cache decoder starts initializing meanwhile, which is a job too
    for(int32_t i = 0; i < 5000 && (!env->app->images_loaded || jobs_pending(env->app->jobs) > 0);
        i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    t->game = app_game_create(env->app, 1);
}

static void images_env_set_cover_of(gui_env_t* env, game_t* game, const char* sample) {
    char path_str[512];
    snprintf(path_str, sizeof(path_str), "%s/%s", TEST_IMAGES_DIR, sample);
    plat_path_t* path = plat_path_init(path_str);
    m_bstring_t data;
    m_bstring_init(data);
    plat_path_read_bytes(path, data);
    app_game_set_cover(
        env->app,
        game,
        m_bstring_view(data, 0, m_bstring_size(data)),
        m_bstring_size(data));
    m_bstring_clear(data);
    plat_path_free(path);
}

static void images_env_set_cover(gui_env_t* env, images_env_t* t, const char* sample) {
    images_env_set_cover_of(env, t->game, sample);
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
    const bool texture = gui_images_texture(&env.gui, t.game->id, &size, NULL) != NULL;
    gui_env_free(&env);
    CHECK_INT(status, GUI_IMAGE_READY);
    CHECK(texture);
    CHECK(size.x > 0.0f && size.y > 0.0f);
    CHECK(t.visible);
}

// Python's caches left as the only copy show like any cover
TEST(python_cache) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    // A 4x4 BC7 texture in Python's zstd compressed KTX
    uint8_t ktx[64 + 4 + 16] = {0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, '\r', '\n', 0x1A, '\n'};
    const uint32_t header[] = {0x04030201, 0, 1, 0, 0x8E8C, 0x1908, 4, 4, 0, 0, 1, 1, 0, 16};
    memcpy(ktx + 12, header, sizeof(header));
    ktx[68] = 0x40;
    uint8_t zst[256];
    const size_t size = ZSTD_compress(zst, sizeof(zst), ktx, sizeof(ktx), 3);
    plat_path_t* path = plat_path_dup(env.app->images_dir);
    plat_path_join(path, "1");
    plat_path_mkdir(path, false);
    plat_path_join(path, "1.bc7.ktx.zst");
    plat_path_write_raw(path, zst, size);
    plat_path_free(path);
    m_string_t name;
    m_string_init_set_cstr(name, "1.bc7.ktx.zst");
    images_covers_set_at(env.app->images_covers, 1, name);
    m_string_clear(name);

    const gui_image_status_t status = images_env_settle(&env, &t);
    ImVec2 size_px = {};
    gui_images_texture(&env.gui, 1, &size_px, NULL);
    gui_env_free(&env);
    CHECK_INT(status, GUI_IMAGE_READY);
    CHECK(size_px.x == 4.0f && size_px.y == 4.0f);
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
    const bool kept = gui_images_texture(&env.gui, t.game->id, &size, NULL) != NULL;
    env.app->settings->unload_offscreen_images = true;
    gui_env_frame(&env);
    gui_images_tick(&env.gui);
    const bool unloaded = gui_images_texture(&env.gui, t.game->id, &size, NULL) == NULL;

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

TEST(visible) {
    // Inside, unchanged
    ImVec2 min = {0.0f, 0.0f};
    ImVec2 max = {100.0f, 100.0f};
    ImVec2 uv_min = {0.25f, 0.25f};
    ImVec2 uv_max = {0.75f, 0.75f};
    ImDrawFlags flags = ImDrawFlags_RoundCornersAll;
    CHECK(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, 1.0f));
    CHECK(min.x == 0.0f && max.x == 100.0f && uv_min.x == 0.25f && uv_max.y == 0.75f);
    CHECK(flags == ImDrawFlags_RoundCornersAll);

    // Past the top left, only the bottom right part is drawn and keeps that corner
    min = (ImVec2){0.0f, 0.0f};
    max = (ImVec2){100.0f, 100.0f};
    uv_min = (ImVec2){-0.5f, -0.5f};
    uv_max = (ImVec2){0.5f, 0.5f};
    flags = ImDrawFlags_RoundCornersAll;
    CHECK(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, 1.0f));
    CHECK(min.x == 50.0f && min.y == 50.0f && max.x == 100.0f && max.y == 100.0f);
    CHECK(uv_min.x == 0.0f && uv_min.y == 0.0f && uv_max.x == 0.5f && uv_max.y == 0.5f);
    CHECK(flags == ImDrawFlags_RoundCornersBottomRight);

    // Past every edge, no corner is rounded
    min = (ImVec2){0.0f, 0.0f};
    max = (ImVec2){100.0f, 100.0f};
    uv_min = (ImVec2){-0.5f, -0.5f};
    uv_max = (ImVec2){1.5f, 1.5f};
    flags = ImDrawFlags_RoundCornersAll;
    CHECK(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, 1.0f));
    CHECK(min.x == 25.0f && max.x == 75.0f && uv_min.x == 0.0f && uv_max.x == 1.0f);
    CHECK(flags == ImDrawFlags_RoundCornersNone);

    // Fully outside
    min = (ImVec2){0.0f, 0.0f};
    max = (ImVec2){100.0f, 100.0f};
    uv_min = (ImVec2){1.5f, 0.0f};
    uv_max = (ImVec2){2.5f, 1.0f};
    flags = ImDrawFlags_RoundCornersAll;
    CHECK(!gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, 1.0f));

    // A quarter uploaded, only its top is drawn and the cut isn't rounded
    min = (ImVec2){0.0f, 0.0f};
    max = (ImVec2){100.0f, 100.0f};
    uv_min = (ImVec2){0.0f, 0.0f};
    uv_max = (ImVec2){1.0f, 1.0f};
    flags = ImDrawFlags_RoundCornersAll;
    CHECK(gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, 0.25f));
    CHECK(min.y == 0.0f && max.y == 25.0f && uv_min.y == 0.0f && uv_max.y == 0.25f);
    CHECK(max.x == 100.0f && uv_max.x == 1.0f);
    CHECK(flags == ImDrawFlags_RoundCornersTop);

    // Cropped below what's uploaded
    min = (ImVec2){0.0f, 0.0f};
    max = (ImVec2){100.0f, 100.0f};
    uv_min = (ImVec2){0.0f, 0.5f};
    uv_max = (ImVec2){1.0f, 1.0f};
    flags = ImDrawFlags_RoundCornersAll;
    CHECK(!gui_ui_image_visible(&min, &max, &uv_min, &uv_max, &flags, 0.25f));
}

// A share of each frame, so about as much is uploaded each second at any refresh rate
TEST(upload_pace) {
    const gui_images_pace_t hz60 = gui_images_upload_pace(60.0f);
    const gui_images_pace_t hz144 = gui_images_upload_pace(144.0f);
    CHECK_INT(hz60.budget_ns, 4166666);
    CHECK_INT(hz144.budget_ns, 1736111);
    CHECK_INT(hz60.budget_ns * 60 / 1000, hz144.budget_ns * 144 / 1000);
    // Smaller bands for smaller budgets
    CHECK_INT(hz60.band_size, 4369065);
    CHECK_INT(hz144.band_size, 1820444);
    CHECK_INT(gui_images_upload_pace(0.0f).budget_ns, hz60.budget_ns);
    // Clamped at very high and low rates
    CHECK_INT(gui_images_upload_pace(500.0f).budget_ns, 1000000);
    CHECK_INT(gui_images_upload_pace(500.0f).band_size, 1024 * 1024);
    CHECK_INT(gui_images_upload_pace(24.0f).budget_ns, 8000000);
}

static void images_env_draw_nothing(gui_env_t* env) {
    UNUSED(env);
}

TEST(zoom_wheel) {
    gui_env_t env;
    gui_env_init(&env, images_env_draw_nothing);
    settings_t* settings = env.app->settings;
    settings->zoom_times = 4.0f;
    settings->zoom_area = 50;

    // Plain wheel and ctrl leave it alone
    gui_ui_image_zoom_wheel(&env.gui, 1.0f, false, false);
    const bool plain = settings->zoom_times == 4.0f && settings->zoom_area == 50;
    // Shift zooms both ways
    gui_ui_image_zoom_wheel(&env.gui, 1.0f, true, false);
    const bool zoomed_in = settings->zoom_times > 4.0f && settings->zoom_area == 50;
    gui_ui_image_zoom_wheel(&env.gui, -2.0f, true, false);
    const bool zoomed_out = settings->zoom_times < 4.0f;
    // Alt resizes both ways
    gui_ui_image_zoom_wheel(&env.gui, 1.0f, false, true);
    const bool bigger = settings->zoom_area == 53;
    gui_ui_image_zoom_wheel(&env.gui, -2.0f, false, true);
    const bool smaller = settings->zoom_area == 47;
    // Smooth scrolling spreads a step over frames
    for(int32_t i = 0; i < 10; i++) {
        gui_ui_image_zoom_wheel(&env.gui, 0.1f, false, true);
    }
    const bool smooth = settings->zoom_area == 50;

    gui_env_free(&env);
    CHECK(plain);
    CHECK(zoomed_in);
    CHECK(zoomed_out);
    CHECK(bigger);
    CHECK(smaller);
    CHECK(smooth);
}

// Compressed in the background, then swapped for the cache without flickering like Python
TEST(compressed_reload) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    images_env_set_cover(&env, &t, "sample.png");
    const gui_image_status_t loaded = images_env_settle(&env, &t);

    env.app->settings->tex_compress = TEX_COMPRESS_BC7;
    app_images_compress_all(env.app);
    const uint32_t version = app_game_cover_version(env.app, t.game->id);
    bool always_shown = true;
    bool reloaded = false;
    for(int32_t i = 0; i < 5000 && !reloaded; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
        plat_run_tick();
        ImVec2 size;
        always_shown &= gui_images_use(&env.gui, t.game->id, NULL) == GUI_IMAGE_READY &&
                        gui_images_texture(&env.gui, t.game->id, &size, NULL) != NULL;
        reloaded = app_game_cover_version(env.app, t.game->id) != version &&
                   jobs_pending(env.app->jobs) == 0;
        plat_time_sleep_ms(1);
    }
    const gui_image_status_t status = images_env_settle(&env, &t);
    plat_path_t* cache = app_game_cache_path(env.app, t.game->id, TEX_COMPRESS_BC7);
    const bool cached = plat_path_is_file(cache);
    plat_path_free(cache);
    gui_env_free(&env);
    CHECK_INT(loaded, GUI_IMAGE_READY);
    CHECK(reloaded);
    CHECK(always_shown);
    CHECK(cached);
    CHECK_INT(status, GUI_IMAGE_READY);
}

// The first frame shows while the rest decodes like Python, and animated images wait for a slot
// without taking a decode slot
TEST(animated_stream) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    env.app->settings->play_gifs = true;
    env.app->settings->anim_compress_covers = ANIM_COMPRESS_DISABLED;
    gui_images_gifs_hold(&env.gui, (size_t)env.app->settings->image_decode_gif_max);
    images_env_set_cover(&env, &t, "rgbrgb.gif");
    const gui_image_status_t first = images_env_settle(&env, &t);
    for(int32_t i = 0; i < 50; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    const size_t waiting = gui_images_uploaded(&env.gui, t.game->id);
    const bool decoding = jobs_pending(env.app->jobs) > 0;
    // Waiting to start playing isn't a stall
    const float32_t stalled = gui_images_stalled(&env.gui, t.game->id);

    gui_images_gifs_hold(&env.gui, 0);
    images_frames_t frames;
    m_string_t error;
    m_string_init(error);
    const bool decoded = images_decode(TEST_IMAGES_DIR "/rgbrgb.gif", true, NULL, &frames, error);
    size_t uploaded = 0;
    for(int32_t i = 0; i < 2000 && (uploaded < frames.count || jobs_pending(env.app->jobs) > 0);
        i++) {
        gui_env_frame(&env);
        gui_images_use(&env.gui, t.game->id, NULL);
        gui_images_tick(&env.gui);
        plat_run_tick();
        uploaded = gui_images_uploaded(&env.gui, t.game->id);
        plat_time_sleep_ms(1);
    }
    gui_env_free(&env);
    CHECK_INT(first, GUI_IMAGE_READY);
    CHECK_INT(waiting, 1);
    CHECK(!decoding);
    CHECK(stalled == 0.0f);
    CHECK(decoded);
    CHECK(frames.count > 1);
    CHECK_INT(uploaded, frames.count);
    images_frames_free(&frames);
    m_string_clear(error);
}

// Animated images waiting for a GIF slot don't hold up still images, even with one decode thread
TEST(animated_waits_aside) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    env.app->settings->play_gifs = true;
    env.app->settings->anim_compress_covers = ANIM_COMPRESS_DISABLED;
    env.app->settings->image_decode_threads = 1;
    gui_images_gifs_hold(&env.gui, (size_t)env.app->settings->image_decode_gif_max);
    game_t* animated = t.game;
    images_env_set_cover(&env, &t, "rgbrgb.gif");
    game_t* still = app_game_create(env.app, 2);
    t.game = still;
    images_env_set_cover(&env, &t, "sample.png");
    gui_image_status_t animated_status = GUI_IMAGE_LOADING;
    gui_image_status_t still_status = GUI_IMAGE_LOADING;
    for(int32_t i = 0; i < 2000 && still_status == GUI_IMAGE_LOADING; i++) {
        gui_env_frame(&env);
        animated_status = gui_images_use(&env.gui, animated->id, NULL);
        still_status = gui_images_use(&env.gui, still->id, NULL);
        gui_images_tick(&env.gui);
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    for(int32_t i = 0; i < 50; i++) {
        gui_env_frame(&env);
        animated_status = gui_images_use(&env.gui, animated->id, NULL);
        gui_images_use(&env.gui, still->id, NULL);
        gui_images_tick(&env.gui);
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    const size_t waiting = gui_images_uploaded(&env.gui, animated->id);
    gui_env_free(&env);
    CHECK_INT(still_status, GUI_IMAGE_READY);
    CHECK_INT(animated_status, GUI_IMAGE_READY);
    CHECK_INT(waiting, 1);
}

// An animated AVIF of frames in different colors, 100 ms each
static bool images_env_write_animation(plat_path_t* path, size_t count) {
    images_frames_t frames = {
        .width = 64,
        .height = 64,
        .pixels = IMAGES_PIXELS_RGBA32,
        .frame_size = 64 * 64 * 4,
        .frames = malloc(count * sizeof(uint8_t*)),
        .durations = malloc(count * sizeof(float32_t)),
        .count = count,
    };
    for(size_t i = 0; i < count; i++) {
        frames.frames[i] = malloc(frames.frame_size);
        for(size_t p = 0; p < frames.frame_size; p += 4) {
            frames.frames[i][p + 0] = (uint8_t)(i * 2);
            frames.frames[i][p + 1] = (uint8_t)(255 - i * 2);
            frames.frames[i][p + 2] = 128;
            frames.frames[i][p + 3] = 255;
        }
        frames.durations[i] = 0.1f;
    }
    m_string_t error;
    m_string_init(error);
    size_t size;
    void* data = images_compress_av1(&frames, 2, &size, error);
    const bool saved = data != NULL && plat_path_write_raw(path, data, size);
    free(data);
    m_string_clear(error);
    images_frames_free(&frames);
    return saved;
}

// Animations decode a few seconds ahead of where they play and wait without a slot after that, so
// they don't keep others from starting
TEST(animated_paced) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    env.app->settings->play_gifs = true;
    env.app->settings->anim_compress_covers = ANIM_COMPRESS_DISABLED;
    t.draw = false;
    plat_path_t* path = plat_path_dup(env.dir);
    plat_path_join(path, "long.avif");
    const bool saved = images_env_write_animation(path, 100);
    m_bstring_t data;
    m_bstring_init(data);
    plat_path_read_bytes(path, data);
    app_game_set_cover(
        env.app,
        t.game,
        m_bstring_view(data, 0, m_bstring_size(data)),
        m_bstring_size(data));
    m_bstring_clear(data);
    plat_path_free(path);

    // Not shown, so it doesn't play
    for(int32_t i = 0; i < 300; i++) {
        gui_env_frame(&env);
        gui_images_use(&env.gui, t.game->id, NULL);
        gui_images_tick(&env.gui);
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    const size_t ahead = gui_images_uploaded(&env.gui, t.game->id);
    const bool idle = jobs_pending(env.app->jobs) == 0;

    // Shown and playing fast, the rest follows
    t.draw = true;
    env.gui.io->DeltaTime = 0.25f;
    size_t uploaded = 0;
    for(int32_t i = 0; i < 3000 && uploaded < 100; i++) {
        gui_env_frame(&env);
        gui_images_tick(&env.gui);
        plat_run_tick();
        uploaded = gui_images_uploaded(&env.gui, t.game->id);
        plat_time_sleep_ms(1);
    }
    gui_env_free(&env);
    CHECK(saved);
    CHECK(ahead >= 14 && ahead <= 17);
    CHECK(idle);
    CHECK_INT(uploaded, 100);
}

static bool images_env_gpu_matches(
    SDL_GPUDevice* gpu,
    SDL_GPUTexture* texture,
    const char* path,
    bool python_cache) {
    images_frames_t frames;
    m_string_t error;
    m_string_init(error);
    const bool decoded = python_cache ? images_decode_python_cache(
                                            path,
                                            false,
                                            (images_gpu_formats_t){.bc7 = true},
                                            NULL,
                                            &frames,
                                            error) :
                                        images_decode(path, false, NULL, &frames, error);
    m_string_clear(error);
    if(!decoded) return false;
    const uint32_t size = (uint32_t)frames.frame_size;
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(
        gpu,
        &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
            .size = size,
        });
    SDL_GPUCommandBuffer* command_buffer = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(command_buffer);
    SDL_DownloadFromGPUTexture(
        copy_pass,
        &(SDL_GPUTextureRegion){
            .texture = texture,
            .w = frames.width,
            .h = frames.height,
            .d = 1,
        },
        &(SDL_GPUTextureTransferInfo){.transfer_buffer = download});
    SDL_EndGPUCopyPass(copy_pass);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command_buffer);
    SDL_WaitForGPUFences(gpu, true, &fence, 1);
    SDL_ReleaseGPUFence(gpu, fence);
    const uint8_t* mapped = SDL_MapGPUTransferBuffer(gpu, download, false);
    const bool matches = memcmp(mapped, frames.frames[0], size) == 0;
    SDL_UnmapGPUTransferBuffer(gpu, download);
    SDL_ReleaseGPUTransferBuffer(gpu, download);
    images_frames_free(&frames);
    return matches;
}

// Python's cache of BC7 blocks, random as they're uploaded as is
static bool images_env_write_bc7(plat_path_t* path, uint32_t width, uint32_t height) {
    const uint32_t blocks_size = ((width + 3) / 4) * ((height + 3) / 4) * 16;
    const size_t ktx_size = 64 + 4 + blocks_size;
    uint8_t* ktx = calloc(ktx_size, 1);
    static const uint8_t magic[] =
        {0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, '\r', '\n', 0x1A, '\n'};
    memcpy(ktx, magic, sizeof(magic));
    const uint32_t header[] =
        {0x04030201, 0, 1, 0, 0x8E8C, 0x1908, width, height, 0, 0, 1, 1, 0, blocks_size};
    memcpy(ktx + 12, header, sizeof(header));
    uint32_t seed = 1;
    for(size_t i = 68; i < ktx_size; i++) {
        seed = seed * 1103515245 + 12345;
        ktx[i] = (uint8_t)(seed >> 16);
    }
    const size_t zst_size = ZSTD_compressBound(ktx_size);
    void* zst = malloc(zst_size);
    const size_t size = ZSTD_compress(zst, zst_size, ktx, ktx_size, 1);
    const bool saved = !ZSTD_isError(size) && plat_path_write_raw(path, zst, size);
    free(zst);
    free(ktx);
    return saved;
}

// Not kept loaded for games that are deleted or moved to another id, as they're never shown again
TEST(forget_gone_games) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    env.app->settings->unload_offscreen_images = false;
    t.draw = false;
    game_t* moved = app_game_create(env.app, 2);
    images_env_set_cover(&env, &t, "sample.png");
    images_env_set_cover_of(&env, moved, "sample.jpg");
    bool ready = false;
    for(int32_t i = 0; i < 2000 && !ready; i++) {
        ready = gui_images_use(&env.gui, 1, NULL) == GUI_IMAGE_READY &&
                gui_images_use(&env.gui, 2, NULL) == GUI_IMAGE_READY;
        gui_images_tick(&env.gui);
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    // Kept while not shown
    gui_images_tick(&env.gui);
    ImVec2 size;
    const bool kept = gui_images_texture(&env.gui, 1, &size, NULL) != NULL &&
                      gui_images_texture(&env.gui, 2, &size, NULL) != NULL;

    app_game_delete(env.app, t.game);
    app_game_make_custom(env.app, moved);
    gui_images_tick(&env.gui);
    const bool deleted = gui_images_texture(&env.gui, 1, &size, NULL) == NULL;
    const bool moved_away = gui_images_texture(&env.gui, 2, &size, NULL) == NULL;
    gui_env_free(&env);
    CHECK(ready);
    CHECK(kept);
    CHECK(deleted);
    CHECK(moved_away);
}

// Takes a while to decode
static bool images_env_write_big(plat_path_t* path) {
    SDL_Surface* surface = SDL_CreateSurface(2400, 2400, SDL_PIXELFORMAT_RGBA32);
    for(int32_t y = 0; y < surface->h; y++) {
        uint8_t* row = (uint8_t*)surface->pixels + (size_t)y * (size_t)surface->pitch;
        for(int32_t x = 0; x < surface->w; x++) {
            row[x * 4 + 0] = (uint8_t)x;
            row[x * 4 + 1] = (uint8_t)y;
            row[x * 4 + 2] = (uint8_t)(x ^ y);
            row[x * 4 + 3] = 255;
        }
    }
    const bool saved = IMG_SavePNG(surface, plat_path_cstr(path));
    SDL_DestroySurface(surface);
    return saved;
}

// The job of an unloaded image can still be running when the gui is freed, and is told it's gone
TEST(free_while_unloading) {
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    env.app->settings->unload_offscreen_images = true;
    plat_path_t* big = plat_path_dup(env.dir);
    plat_path_join(big, "big.png");
    const bool saved = images_env_write_big(big);
    m_bstring_t data;
    m_bstring_init(data);
    plat_path_read_bytes(big, data);
    app_game_set_cover(
        env.app,
        t.game,
        m_bstring_view(data, 0, m_bstring_size(data)),
        m_bstring_size(data));
    m_bstring_clear(data);
    plat_path_free(big);

    gui_images_use(&env.gui, t.game->id, NULL);
    gui_images_tick(&env.gui);
    // Not used this frame, its job is cancelled while it's decoding
    gui_images_tick(&env.gui);
    gui_env_free(&env);
    CHECK(saved);
}

// Several images share the staging buffer each frame, and ones bigger than it are uploaded in bands
// without growing it, shown from the top as they're uploaded
TEST(upload_gpu) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_GPUDevice* gpu = NULL;
    if(SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        gpu = SDL_CreateGPUDevice(
            SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL,
            false,
            NULL);
    }
    if(gpu == NULL) {
        PLAT_LOG_W("Test", "No GPU device, skipping: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return;
    }
    gui_env_t env;
    images_env_t t;
    images_env_init(&env, &t);
    env.gui.window_gpu = gpu;
    env.app->settings->play_gifs = false;
    env.app->settings->tex_compress_covers = false;

    plat_path_t* big = plat_path_dup(env.dir);
    plat_path_join(big, "big.png");
    const bool saved = images_env_write_big(big);

    // Not a multiple of the block size, so the last band is cut short
    const bool bc7 = SDL_GPUTextureSupportsFormat(
        gpu,
        SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM,
        SDL_GPU_TEXTURETYPE_2D,
        SDL_GPU_TEXTUREUSAGE_SAMPLER);
    gui_images_gpu_formats_set(&env.gui, (images_gpu_formats_t){.bc7 = bc7});
    const size_t count = bc7 ? 6 : 5;
    plat_path_t* cache = plat_path_dup(env.app->images_dir);
    plat_path_join(cache, "6");
    plat_path_mkdir(cache, false);
    plat_path_join(cache, "6.bc7.ktx.zst");
    const bool cache_saved = !bc7 || images_env_write_bc7(cache, 2402, 2402);

    const char* samples[] = {"sample.png", "sample.jpg", "sample.webp", "rgbrgb.png", NULL};
    char paths[6][512];
    game_t* games[6];
    for(size_t i = 0; i < count; i++) {
        if(i == 5) {
            snprintf(paths[i], sizeof(paths[i]), "%s", plat_path_cstr(cache));
            games[i] = app_game_create(env.app, 6);
            m_string_t name;
            m_string_init_set_cstr(name, "6.bc7.ktx.zst");
            images_covers_set_at(env.app->images_covers, 6, name);
            m_string_clear(name);
            continue;
        }
        if(samples[i] != NULL) {
            snprintf(paths[i], sizeof(paths[i]), "%s/%s", TEST_IMAGES_DIR, samples[i]);
        } else {
            snprintf(paths[i], sizeof(paths[i]), "%s", plat_path_cstr(big));
        }
        games[i] = i == 0 ? t.game : app_game_create(env.app, (game_id_t)i + 1);
        plat_path_t* path = plat_path_init(paths[i]);
        m_bstring_t data;
        m_bstring_init(data);
        plat_path_read_bytes(path, data);
        app_game_set_cover(
            env.app,
            games[i],
            m_bstring_view(data, 0, m_bstring_size(data)),
            m_bstring_size(data));
        m_bstring_clear(data);
        plat_path_free(path);
    }
    plat_path_free(big);
    plat_path_free(cache);

    // All decoded before uploading, so they're staged together
    for(size_t i = 0; i < count; i++) {
        gui_images_use(&env.gui, games[i]->id, NULL);
    }
    gui_images_tick(&env.gui);
    for(int32_t i = 0; i < 5000 && jobs_pending(env.app->jobs) > 0; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    plat_run_tick();
    size_t ready = 0;
    size_t partial_frames = 0;
    bool partial_grows = true;
    bool partial_hidden = true;
    float32_t partial_last = 0.0f;
    for(int32_t i = 0; i < 100 && ready < count; i++) {
        gui_env_frame(&env);
        ready = 0;
        for(size_t j = 0; j < count; j++) {
            ready += gui_images_use(&env.gui, games[j]->id, NULL) == GUI_IMAGE_READY;
        }
        ImVec2 size;
        float32_t loaded;
        if(gui_images_texture(&env.gui, games[4]->id, &size, &loaded) != NULL && loaded < 1.0f) {
            partial_frames++;
            partial_grows = partial_grows && loaded > partial_last && loaded > 0.0f;
            partial_last = loaded;
            partial_hidden = partial_hidden &&
                             gui_images_texture(&env.gui, games[4]->id, &size, NULL) == NULL;
        }
        gui_images_tick(&env.gui);
        plat_run_tick();
    }
    ImVec2 big_size;
    float32_t big_loaded = 0.0f;
    gui_images_texture(&env.gui, games[4]->id, &big_size, &big_loaded);
    const uint32_t staging_size = gui_images_staging_size(&env.gui);
    bool matches[6] = {};
    for(size_t i = 0; i < count; i++) {
        ImVec2 size;
        SDL_GPUTexture* texture = gui_images_texture(&env.gui, games[i]->id, &size, NULL);
        matches[i] = texture != NULL && images_env_gpu_matches(gpu, texture, paths[i], i == 5);
    }
    gui_env_free(&env);
    SDL_DestroyGPUDevice(gpu);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    CHECK(saved);
    CHECK(cache_saved);
    CHECK_INT(ready, count);
    CHECK_INT(staging_size, 16 * 1024 * 1024);
    CHECK(partial_frames > 0);
    CHECK(partial_grows);
    CHECK(partial_hidden);
    CHECK(big_loaded == 1.0f);
    for(size_t i = 0; i < count; i++) {
        CHECK(matches[i]);
    }
}
