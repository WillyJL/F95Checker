#include "_app.h"

#include "images/layout.h"

#define PFX "App"

typedef struct {
    app_t* app;
    plat_path_t* images_dir;
    game_id_t id;
} app_images_job_t;

static app_images_job_t* app_images_job_init(app_t* app, game_id_t id) {
    app_images_job_t* job = malloc(sizeof(app_images_job_t));
    job->app = app;
    job->images_dir = plat_path_dup(app->images_dir);
    job->id = id;
    return job;
}

static void app_images_job_free(void* ctx, bool cancelled) {
    UNUSED(cancelled);
    app_images_job_t* job = ctx;
    plat_path_free(job->images_dir);
    free(job);
}

static void app_images_migrate_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_images_job_t* migrate = ctx;
    images_migrate(migrate->images_dir);
}

static void app_images_migrate_done(void* ctx, bool cancelled) {
    app_images_job_t* migrate = ctx;
    if(!cancelled) {
        migrate->app->images_migrated = true;
    }
    app_images_job_free(ctx, cancelled);
}

void app_images_init(app_t* app) {
    app->images_dir = plat_path_dup(app->data_dir);
    plat_path_join(app->images_dir, "images");
    plat_path_mkdir(app->images_dir, true);
    app->images_migrated = false;
    jobs_submit(
        app->jobs,
        app_images_migrate_work,
        app_images_migrate_done,
        app_images_job_init(app, 0));
}

void app_images_free(app_t* app) {
    plat_path_free(app->images_dir);
}

void app_images_game_move(app_t* app, game_id_t old_id, game_id_t new_id) {
    images_game_move(app->images_dir, old_id, new_id);
}

static void app_images_delete_work(job_t* job, void* ctx) {
    UNUSED(job);
    app_images_job_t* del = ctx;
    images_game_delete(del->images_dir, del->id, false);
}

void app_images_game_delete(app_t* app, game_id_t id) {
    jobs_submit(
        app->jobs,
        app_images_delete_work,
        app_images_job_free,
        app_images_job_init(app, id));
}
