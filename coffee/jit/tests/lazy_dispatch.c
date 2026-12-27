/* Standalone regression test. Build this file alone, with -pthread on POSIX.
 * Park materialization at a known unit to make promotion and retirement
 * races deterministic. No Coffee compiler, JIT mappings or host DLL needed. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define current_thread() GetCurrentThreadId()
#define same_thread(a, b) ((a) == (b))
typedef DWORD thread_id;
static void pause_test(void) { Sleep(1); }
#else
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <pthread.h>
#include <sys/wait.h>
#include <unistd.h>
#define current_thread() pthread_self()
#define same_thread(a, b) pthread_equal(a, b)
typedef pthread_t thread_id;
static void pause_test(void) {
    struct timespec t = {0, 1000000};
    nanosleep(&t, NULL);
}
#endif
#include <stdio.h>
#include "../native/lazy_dispatch.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "lazy_dispatch:%d: %s\n", __LINE__, #c); exit(1); } } while (0)

static int parked, block_at, count, order[16];
static thread_id threads[16];

int64_t cfjit_materialize(int64_t ctx, int64_t module, int64_t id) {
    CHECK(ctx == 42 && module > 0);
    acquire();  /* Would deadlock if the scheduler called us under its lock. */
    CHECK(count < 16);
    order[count] = (int)id;
    threads[count++] = current_thread();
    if (id == block_at) {
        parked = 1;
        while (parked) sleep_locked();
    }
    release();
    return id == 5 ? -4 : 0;
}

typedef struct {
    int module, index;
    int64_t result;
    worker_handle thread;
} request;

static WORKER_ENTRY run_request(void *arg) {
    request *r = arg;
    if (r->index < 0) r->result = cfjit_sched_cancel(42, r->module);
    else r->result = cfjit_sched_wait(42, r->module, r->index);
    return 0;
}

static void submit(request *r, int module, int index) {
    r->module = module;
    r->index = index;
    CHECK(launch(&r->thread, run_request, r));
}

static void finish(request *r, int result) {
    join_worker(r->thread);
    CHECK(r->result == result);
}

static void await_state(int module, int id) {
    for (int i = 0; i < 5000; ++i) {
        acquire();
        generation *g = lookup(42, module);
        CHECK(g != NULL);
        int ready = id == -3 ? g->state == FINISHED || g->state == JOINED :
                    id == -2 ? g->state == JOINING :
                    id == -1 ? parked : g->units[id].state == DEMANDED;
        release();
        if (ready) return;
        pause_test();
    }
    CHECK(0 && "scheduler timeout");
}

static void resume_compiler(void) {
    acquire();
    parked = 0;
    notify();
    release();
}

static void bounds(void) {
    CHECK(!cfjit_sched_start(42, 0, 1));
    CHECK(!cfjit_sched_start(42, 1, 0));
    CHECK(!cfjit_sched_start(42, 1, MAX_UNITS + 1));
    for (int i = 1; i <= MAX_GROUPS; ++i) CHECK(cfjit_sched_start(42, i, 1));
    CHECK(!cfjit_sched_start(42, 1, 1));
    CHECK(!cfjit_sched_start(42, MAX_GROUPS + 1, 1));
    CHECK(cfjit_sched_wait(42, 1, -1) == -1);
    CHECK(cfjit_sched_wait(42, 1, 1) == -1);
    CHECK(cfjit_sched_wait(42, 0, 0) == -1);
    CHECK(cfjit_sched_pause(0));
    cfjit_sched_resume();
    CHECK(!cfjit_sched_cancel(42, 0));
    CHECK(!count);
}

static void demand(void) {
    request a, b, c;
    count = 0;
    block_at = 0;
    CHECK(cfjit_sched_start(42, 50, 7));
    CHECK(!cfjit_sched_wait(42, 50, 4));
    await_state(50, -1);
    CHECK(same_thread(threads[0], current_thread()));
    CHECK(!same_thread(threads[1], current_thread()));
    CHECK(!cfjit_sched_pause(0));
    cfjit_sched_resume();
    submit(&a, 50, 5);
    await_state(50, 5);
    submit(&b, 50, 5);
    submit(&c, 50, 6);
    await_state(50, 6);
    resume_compiler();
    finish(&a, -4);
    finish(&b, -4);
    finish(&c, 0);
    await_state(50, -3);
    CHECK(cfjit_sched_pause(1));
    cfjit_sched_resume();
    CHECK(cfjit_sched_wait(42, 50, 5) == -4);
    CHECK(!cfjit_sched_wait(42, 50, 3));
    CHECK(!cfjit_sched_cancel(42, 50));
    int expected[] = {4, 0, 5, 6, 1, 2, 3};
    CHECK(count == 7 && !memcmp(order, expected, sizeof expected));
}

static void retirement(void) {
    request first, waiting, cancel, cancel_again;
    count = 0;
    block_at = 2;
    CHECK(cfjit_sched_start(42, 60, 4));
    submit(&first, 60, 2);
    await_state(60, -1);
    CHECK(!cfjit_sched_stop(42, 60));
    submit(&cancel, 60, -1);
    CHECK(cfjit_sched_wait(42, 60, 1) == -1);
    CHECK(cfjit_sched_start(42, 61, 1));
    CHECK(!cfjit_sched_wait(42, 61, 0));
    resume_compiler();
    finish(&first, -1);
    finish(&cancel, 0);
    CHECK(count == 2 && !cfjit_sched_wait(42, 61, 0));

    block_at = 0;
    CHECK(cfjit_sched_start(42, 62, 4));
    CHECK(!cfjit_sched_wait(42, 62, 1));
    await_state(62, -1);
    submit(&waiting, 62, 3);
    await_state(62, 3);
    CHECK(!cfjit_sched_stop(42, 0));
    finish(&waiting, -1);
    submit(&cancel, 0, -1);
    await_state(62, -2);
    submit(&cancel_again, 62, -1);
    CHECK(!cfjit_sched_pause(0));
    cfjit_sched_resume();
    resume_compiler();
    finish(&cancel, 0);
    finish(&cancel_again, 0);
    CHECK(count == 4 && !lookup(42, 0));
    CHECK(cfjit_sched_pause(1));
    cfjit_sched_resume();
}

static void snapshot(void) {
    count = 0;
    block_at = 0;
    CHECK(cfjit_sched_start(42, 70, 6));
    CHECK(!cfjit_sched_wait(42, 70, 2));
    await_state(70, -1);
    CHECK(!cfjit_sched_pause(0)); /* Polling must not block on the compiler. */
    resume_compiler();
    CHECK(cfjit_sched_pause(1));
    CHECK(count == 2 && lookup(42, 70)->state == DORMANT);
    CHECK(!cfjit_sched_wait(42, 70, 4));
    CHECK(count == 3 && same_thread(threads[2], current_thread()));
    CHECK(lookup(42, 70)->state == DORMANT);
#ifndef _WIN32
    pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        if (cfjit_sched_wait(42, 70, 3) || lookup(42, 70)->state != DORMANT) _exit(1);
        _exit(0);
    }
    int status;
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
#endif
    cfjit_sched_resume();
    await_state(70, -3);
    CHECK(!cfjit_sched_cancel(42, 0));
    int expected[] = {2, 0, 4, 1, 3, 5};
    CHECK(count == 6 && !memcmp(order, expected, sizeof expected));
}

int main(void) {
    bounds();
    demand();
    retirement();
    snapshot();
#ifdef _WIN32
    DWORD before, after;
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &before));
#endif
    for (int i = 0; i < 16; ++i) {
        demand();
        retirement();
    }
#ifdef _WIN32
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &after) && before == after);
#endif
    puts("PASS lazy dispatch: queue bounds, priority, errors, stop, join, replacement, snapshot");
    return 0;
}
