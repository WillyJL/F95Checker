#define TEST_SUITE "jobs"
#include "test.h"

#include "jobs/jobs.h"

#include <stdatomic.h>

#define WAIT_MS 5000

typedef struct {
    plat_semaphore_t* started;
    plat_semaphore_t* resume;
    plat_thread_t* work_thread;
    atomic_int worked;
    int32_t done;
    int32_t cancelled;
} job_state_t;

static void job_state_init(job_state_t* state) {
    *state = (job_state_t){
        .started = plat_semaphore_alloc(1000, 0),
        .resume = plat_semaphore_alloc(1000, 0),
    };
}

static void job_state_free(job_state_t* state) {
    plat_semaphore_free(state->started);
    plat_semaphore_free(state->resume);
}

static void work_count(job_t* job, void* ctx) {
    UNUSED(job);
    job_state_t* state = ctx;
    atomic_fetch_add(&state->worked, 1);
}

static void work_blocked(job_t* job, void* ctx) {
    job_state_t* state = ctx;
    state->work_thread = plat_thread_get_current();
    plat_semaphore_give(state->started);
    plat_semaphore_take(state->resume, WAIT_MS);
    work_count(job, ctx);
}

static void work_until_cancelled(job_t* job, void* ctx) {
    job_state_t* state = ctx;
    plat_semaphore_give(state->started);
    while(!job_is_cancelled(job)) {
        plat_thread_yield();
    }
    atomic_fetch_add(&state->worked, 1);
}

static void done_count(void* ctx, bool cancelled) {
    job_state_t* state = ctx;
    // Would be set if this was a worker
    plat_assert(plat_thread_get_current() == NULL);
    state->done++;
    if(cancelled) state->cancelled++;
}

static bool wait_jobs(jobs_t* jobs) {
    const plat_time_ms_t deadline = plat_time_get_mono_ms() + WAIT_MS;
    while(jobs_pending(jobs) > 0) {
        if(plat_time_get_mono_ms() > deadline) return false;
        plat_run_tick();
        plat_thread_yield();
    }
    return true;
}

TEST(done_on_main_thread) {
    job_state_t state;
    job_state_init(&state);
    jobs_t* jobs = jobs_init(1, 1, PLAT_TIMEOUT_FOREVER);
    jobs_submit(jobs, work_blocked, done_count, &state);
    CHECK(plat_semaphore_take(state.started, WAIT_MS));
    CHECK(state.work_thread != NULL);
    CHECK_INT(jobs_pending(jobs), 1);
    plat_run_tick();
    CHECK_INT(state.done, 0);

    plat_semaphore_give(state.resume);
    CHECK(wait_jobs(jobs));
    CHECK_INT(state.worked, 1);
    CHECK_INT(state.done, 1);
    CHECK_INT(state.cancelled, 0);
    jobs_free(jobs);
    job_state_free(&state);
}

TEST(many) {
    job_state_t state;
    job_state_init(&state);
    jobs_t* jobs = jobs_init(8, 8, PLAT_TIMEOUT_FOREVER);
    for(int32_t i = 0; i < 1000; i++) {
        jobs_submit(jobs, work_count, done_count, &state);
    }
    CHECK(wait_jobs(jobs));
    CHECK_INT(state.worked, 1000);
    CHECK_INT(state.done, 1000);
    CHECK_INT(state.cancelled, 0);
    jobs_free(jobs);
    job_state_free(&state);
}

TEST(cancel_queued_skips_work) {
    job_state_t blocker;
    job_state_t state;
    job_state_init(&blocker);
    job_state_init(&state);
    jobs_t* jobs = jobs_init(1, 1, PLAT_TIMEOUT_FOREVER);
    jobs_submit(jobs, work_blocked, done_count, &blocker);
    CHECK(plat_semaphore_take(blocker.started, WAIT_MS));
    job_cancel(jobs_submit(jobs, work_count, done_count, &state));
    plat_semaphore_give(blocker.resume);

    CHECK(wait_jobs(jobs));
    CHECK_INT(blocker.cancelled, 0);
    CHECK_INT(state.worked, 0);
    CHECK_INT(state.done, 1);
    CHECK_INT(state.cancelled, 1);
    jobs_free(jobs);
    job_state_free(&blocker);
    job_state_free(&state);
}

TEST(cancel_running) {
    job_state_t state;
    job_state_init(&state);
    jobs_t* jobs = jobs_init(1, 1, PLAT_TIMEOUT_FOREVER);
    job_t* job = jobs_submit(jobs, work_until_cancelled, done_count, &state);
    CHECK(plat_semaphore_take(state.started, WAIT_MS));
    job_cancel(job);
    CHECK(wait_jobs(jobs));
    CHECK_INT(state.worked, 1);
    CHECK_INT(state.cancelled, 1);
    jobs_free(jobs);
    job_state_free(&state);
}

TEST(cancel_finished_before_delivery) {
    job_state_t state;
    job_state_init(&state);
    jobs_t* jobs = jobs_init(1, 1, PLAT_TIMEOUT_FOREVER);
    job_t* job = jobs_submit(jobs, work_blocked, done_count, &state);
    CHECK(plat_semaphore_take(state.started, WAIT_MS));
    plat_semaphore_give(state.resume);
    while(atomic_load(&state.worked) == 0) {
        plat_thread_yield();
    }
    job_cancel(job);
    CHECK(wait_jobs(jobs));
    CHECK_INT(state.done, 1);
    CHECK_INT(state.cancelled, 1);
    jobs_free(jobs);
    job_state_free(&state);
}

TEST(free_cancels_everything) {
    job_state_t state;
    job_state_init(&state);
    jobs_t* jobs = jobs_init(2, 2, PLAT_TIMEOUT_FOREVER);
    jobs_submit(jobs, work_until_cancelled, done_count, &state);
    jobs_submit(jobs, work_until_cancelled, done_count, &state);
    CHECK(plat_semaphore_take(state.started, WAIT_MS));
    CHECK(plat_semaphore_take(state.started, WAIT_MS));
    for(int32_t i = 0; i < 100; i++) {
        jobs_submit(jobs, work_count, done_count, &state);
    }
    jobs_free(jobs);
    CHECK_INT(state.worked, 2);
    CHECK_INT(state.done, 102);
    CHECK_INT(state.cancelled, 102);
    job_state_free(&state);
}

static void work_together(job_t* job, void* ctx) {
    UNUSED(job);
    job_state_t* state = ctx;
    atomic_fetch_add(&state->worked, 1);
    // Only done once all of them run at the same time
    const plat_time_ms_t deadline = plat_time_get_mono_ms() + WAIT_MS;
    while(atomic_load(&state->worked) < 8 && plat_time_get_mono_ms() < deadline) {
        plat_thread_yield();
    }
    if(atomic_load(&state->worked) >= 8) {
        plat_semaphore_give(state->started);
    }
}

// Every job starts right away while below the maximum, extra threads stop once idle
TEST(threads_on_demand) {
    job_state_t state;
    job_state_init(&state);
    jobs_t* jobs = jobs_init(1, 16, 50);
    CHECK_INT(jobs_threads(jobs), 1);
    for(int32_t i = 0; i < 8; i++) {
        jobs_submit(jobs, work_together, done_count, &state);
    }
    CHECK(wait_jobs(jobs));
    int32_t together = 0;
    while(plat_semaphore_take(state.started, 0)) {
        together++;
    }
    const plat_time_ms_t deadline = plat_time_get_mono_ms() + WAIT_MS;
    while(jobs_threads(jobs) > 1 && plat_time_get_mono_ms() < deadline) {
        plat_time_sleep_ms(10);
    }
    const size_t idle = jobs_threads(jobs);
    // Started again when needed
    jobs_submit(jobs, work_count, done_count, &state);
    CHECK(wait_jobs(jobs));
    jobs_free(jobs);
    job_state_free(&state);
    CHECK_INT(together, 8);
    CHECK_INT(idle, 1);
    CHECK_INT(atomic_load(&state.worked), 9);
}

static void work_waiting(job_t* job, void* ctx) {
    job_state_t* state = ctx;
    plat_semaphore_give(state->started);
    plat_semaphore_take(state->resume, WAIT_MS);
    work_count(job, ctx);
}

// Never more than the maximum, the rest waits in the queue
TEST(threads_max) {
    job_state_t state;
    job_state_init(&state);
    jobs_t* jobs = jobs_init(1, 2, PLAT_TIMEOUT_FOREVER);
    for(int32_t i = 0; i < 4; i++) {
        jobs_submit(jobs, work_waiting, done_count, &state);
    }
    const bool two = plat_semaphore_take(state.started, WAIT_MS) &&
                     plat_semaphore_take(state.started, WAIT_MS);
    const bool third = plat_semaphore_take(state.started, 200);
    const size_t threads = jobs_threads(jobs);
    for(int32_t i = 0; i < 4; i++) {
        plat_semaphore_give(state.resume);
    }
    CHECK(wait_jobs(jobs));
    jobs_free(jobs);
    job_state_free(&state);
    CHECK(two);
    CHECK(!third);
    CHECK_INT(threads, 2);
    CHECK_INT(state.done, 4);
}
