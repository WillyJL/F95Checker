#pragma once

#include <plat/plat.h>

// Pool of worker threads for blocking work, like decoding, hashing or filesystem scans.
// Only the main thread can call these functions, except job_is_cancelled().
typedef struct jobs_t jobs_t;

// Valid from jobs_submit() until its done function returns
typedef struct job_t job_t;

// Runs on a worker, must only touch what ctx owns. Long work should check job_is_cancelled().
typedef void (*job_work_t)(job_t* job, void* ctx);

// Runs on the main thread from plat_run_tick(), exactly once for each job, and must free ctx.
// When cancelled, work might have been skipped or interrupted and the result must not be applied.
// Objects the result is for might be gone by now, so look them up by id.
typedef void (*job_done_t)(void* ctx, bool cancelled);

// Threads are started when a job is submitted and none is idle, up to max_threads, so how many
// run at once is up to who submits them. Ones above min_threads stop after idle_ms without jobs.
jobs_t* jobs_init(size_t min_threads, size_t max_threads, plat_timeout_t idle_ms);
// Cancels all jobs and waits for them to be done
void jobs_free(jobs_t* jobs);

job_t* jobs_submit(jobs_t* jobs, job_work_t work, job_done_t done, void* ctx);
size_t jobs_pending(const jobs_t* jobs);
// Started and not stopped yet
size_t jobs_threads(jobs_t* jobs);

void job_cancel(job_t* job);
bool job_is_cancelled(const job_t* job);
