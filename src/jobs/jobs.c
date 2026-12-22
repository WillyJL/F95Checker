#include "jobs.h"

#include <SDL3/SDL_thread.h>
#include <stdatomic.h>

#define PFX "Jobs"

#define JOBS_THREAD_STACK (1024 * 1024)

struct job_t {
    jobs_t* jobs;
    job_work_t work;
    job_done_t done;
    void* ctx;
    atomic_bool cancelled;
};

M_LIST_DUALF_DEF(job_ptr_queue, job_t*, M_PTR_OPLIST)
#define M_OPL_job_ptr_queue_t() M_LIST_DUALF_OPLIST(job_ptr_queue, M_PTR_OPLIST)

M_ARRAY_DEF(jobs_thread_array, plat_thread_t*, M_PTR_OPLIST)
#define M_OPL_jobs_thread_array_t() M_ARRAY_OPLIST(jobs_thread_array, M_PTR_OPLIST)

struct jobs_t {
    jobs_thread_array_t threads;
    // Given once for each queued job, and once for each thread when quitting
    plat_semaphore_t* available;

    // Protects queue
    plat_mutex_t* mutex;
    job_ptr_queue_t queue;

    // Cancels every job, and threads stop once the queue is empty
    atomic_bool quit;

    // Submitted and not done yet, only used on the main thread
    size_t pending;
};

static void jobs_deliver(void* ctx) {
    job_t* job = ctx;
    job->done(job->ctx, job_is_cancelled(job));
    job->jobs->pending--;
    free(job);
}

static plat_thread_result_t jobs_thread(void* ctx) {
    jobs_t* jobs = ctx;
    PLAT_LOG_T(PFX, "Thread started");

    while(true) {
        plat_semaphore_take(jobs->available, PLAT_TIMEOUT_FOREVER);

        job_t* job = NULL;
        plat_mutex_acquire(jobs->mutex, PLAT_TIMEOUT_FOREVER);
        if(!job_ptr_queue_empty_p(jobs->queue)) {
            job_ptr_queue_pop_front(&job, jobs->queue);
        }
        plat_mutex_release(jobs->mutex);
        if(job == NULL) break;

        if(!job_is_cancelled(job)) {
            job->work(job, job->ctx);
        }
        // Main thread can free the job at any point after this
        plat_run_soon(jobs_deliver, job);
    }

    PLAT_LOG_T(PFX, "Thread stopped");
    // Jobs can call SDL, which keeps thread locals like the error message only freed by this
    SDL_CleanupTLS();
    return 0;
}

jobs_t* jobs_init(size_t threads) {
    plat_assert(threads > 0);

    jobs_t* jobs = malloc(sizeof(jobs_t));
    jobs->available = plat_semaphore_alloc(INT32_MAX, 0);
    jobs->mutex = plat_mutex_alloc(PLAT_MUTEX_TYPE_NORMAL);
    job_ptr_queue_init(jobs->queue);
    atomic_init(&jobs->quit, false);
    jobs->pending = 0;

    jobs_thread_array_init(jobs->threads);
    for(size_t i = 0; i < threads; i++) {
        jobs_thread_array_push_back(
            jobs->threads,
            plat_thread_start("job", jobs_thread, jobs, JOBS_THREAD_STACK));
    }

    PLAT_LOG_D(PFX, "Started %zu threads", threads);
    return jobs;
}

void jobs_free(jobs_t* jobs) {
    PLAT_LOG_D(PFX, "Stopping threads, %zu jobs pending...", jobs->pending);
    atomic_store(&jobs->quit, true);
    for(size_t i = 0; i < jobs_thread_array_size(jobs->threads); i++) {
        plat_semaphore_give(jobs->available);
    }
    for each(plat_thread_t**, thread, jobs_thread_array_t, jobs->threads) {
        plat_thread_join(*thread, NULL, PLAT_TIMEOUT_FOREVER);
    }

    // Every job was handed back by now, let them free what they own
    while(jobs->pending > 0) {
        plat_run_tick();
    }

    jobs_thread_array_clear(jobs->threads);
    job_ptr_queue_clear(jobs->queue);
    plat_mutex_free(jobs->mutex);
    plat_semaphore_free(jobs->available);
    free(jobs);
}

job_t* jobs_submit(jobs_t* jobs, job_work_t work, job_done_t done, void* ctx) {
    plat_assert(work);
    plat_assert(done);
    // Threads might have already stopped, so it would never be done
    plat_assert(!atomic_load(&jobs->quit));

    job_t* job = malloc(sizeof(job_t));
    job->jobs = jobs;
    job->work = work;
    job->done = done;
    job->ctx = ctx;
    atomic_init(&job->cancelled, false);
    jobs->pending++;

    plat_mutex_acquire(jobs->mutex, PLAT_TIMEOUT_FOREVER);
    job_ptr_queue_push_back(jobs->queue, job);
    plat_mutex_release(jobs->mutex);
    plat_semaphore_give(jobs->available);
    return job;
}

size_t jobs_pending(const jobs_t* jobs) {
    return jobs->pending;
}

void job_cancel(job_t* job) {
    atomic_store(&job->cancelled, true);
}

bool job_is_cancelled(const job_t* job) {
    // Quitting cancels everything, including finished jobs that were not delivered yet
    return atomic_load(&job->cancelled) || atomic_load(&job->jobs->quit);
}
