/* Private to the platform gate. The scheduler holds integer handles only.
 * Coffee owns source bytes, code generation and publication. It can start
 * a generation under its registry lock, but waits and cancels outside it.
 * No worker enters Coffee holding the scheduler lock. */
#ifndef CFJIT_LAZY_DISPATCH_H
#define CFJIT_LAZY_DISPATCH_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_GROUPS = 16, MAX_UNITS = 65536, STACK_BYTES = 32 * 1024 * 1024 };

#ifdef _WIN32
#include <windows.h>
typedef HANDLE worker_handle;
#define WORKER_ENTRY DWORD WINAPI
static SRWLOCK schedule_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE changed = CONDITION_VARIABLE_INIT;
static void acquire(void) { AcquireSRWLockExclusive(&schedule_lock); }
static void release(void) { ReleaseSRWLockExclusive(&schedule_lock); }
static void notify(void) { WakeAllConditionVariable(&changed); }
static void sleep_locked(void) {
    if (!SleepConditionVariableSRW(&changed, &schedule_lock, INFINITE, 0)) abort();
}
static int launch(worker_handle *thread, LPTHREAD_START_ROUTINE fn, void *arg) {
    *thread = CreateThread(NULL, STACK_BYTES, fn, arg, 0, NULL);
    return *thread != NULL;
}
static void join_worker(worker_handle thread) {
    if (WaitForSingleObject(thread, INFINITE) != WAIT_OBJECT_0 || !CloseHandle(thread))
        abort();
}
#else
#include <pthread.h>
typedef pthread_t worker_handle;
#define WORKER_ENTRY void *
static pthread_mutex_t schedule_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static void acquire(void) { pthread_mutex_lock(&schedule_lock); }
static void release(void) { pthread_mutex_unlock(&schedule_lock); }
static void notify(void) { pthread_cond_broadcast(&changed); }
static void sleep_locked(void) {
    if (pthread_cond_wait(&changed, &schedule_lock)) abort();
}
static int launch(worker_handle *thread, void *(*fn)(void *), void *arg) {
    pthread_attr_t attr;
    if (pthread_attr_init(&attr)) return 0;
    int ok = !pthread_attr_setstacksize(&attr, STACK_BYTES) &&
             !pthread_create(thread, &attr, fn, arg);
    pthread_attr_destroy(&attr);
    return ok;
}
static void join_worker(worker_handle thread) {
    if (pthread_join(thread, NULL)) abort();
}
#endif

extern int64_t cfjit_materialize(int64_t, int64_t, int64_t)
#if !defined(_WIN32)
    __attribute__((visibility("hidden")))
#endif
    ;

typedef struct {
    int64_t result;
    enum { PENDING, DEMANDED, COMPILING, COMPLETE } state;
    int next;
} unit;

typedef struct {
    int64_t ctx, module;
    unit *units;
    int count, completed, cursor, head, tail, stopped;
    enum { DORMANT, CALLER, ACTIVE, FINISHED, JOINING, JOINED } state;
    worker_handle thread;
} generation;

static generation groups[MAX_GROUPS];
static int suspended;

static generation *lookup(int64_t ctx, int64_t module) {
    for (int i = 0; i < MAX_GROUPS; ++i)
        if (groups[i].units && groups[i].ctx == ctx && (!module || groups[i].module == module))
            return &groups[i];
    return NULL;
}

/* A unit can enter the demand FIFO only once. Background work needs
 * only a cursor and skips all previously promoted units. */
static void promote(generation *g, int id) {
    if (g->units[id].state != PENDING) return;
    g->units[id].state = DEMANDED;
    g->units[id].next = -1;
    if (g->head < 0) g->head = id;
    else g->units[g->tail].next = id;
    g->tail = id;
}

static int next_unit(generation *g) {
    if (g->head >= 0) {
        int id = g->head;
        g->head = g->units[id].next;
        return id;
    }
    while (g->cursor < g->count) {
        int id = g->cursor++;
        if (g->units[id].state == PENDING) return id;
    }
    return -1;
}

static void compile_one(generation *g, int id) {
    g->units[id].state = COMPILING;
    release();
    int64_t result = cfjit_materialize(g->ctx, g->module, id);
    acquire();
    g->units[id].result = result;
    g->units[id].state = COMPLETE;
    ++g->completed;
    notify();
}

static WORKER_ENTRY compile_units(void *arg) {
    generation *g = arg;
    acquire();
    while (!suspended && !g->stopped && g->completed < g->count)
        compile_one(g, next_unit(g));
    if (g->state == ACTIVE) g->state = FINISHED;
    notify();
    release();
    return 0;
}

/* Exclusive join ownership protects the slot while the mutex is dropped.
 * Never detach: a successful close must be a safe library unload boundary. */
static void reap(generation *g) {
    g->state = JOINING;
    release();
    join_worker(g->thread);
    acquire();
    g->state = g->stopped || g->completed == g->count ? JOINED : DORMANT;
    notify();
}

static void dispatch_tail(generation *g) {
    if (g->stopped || g->completed == g->count) g->state = JOINED;
    else if (!suspended && launch(&g->thread, compile_units, g)) g->state = ACTIVE;
    else g->state = DORMANT;
}

int64_t cfjit_sched_start(int64_t ctx, int64_t module, int64_t count) {
    if (ctx <= 0 || module <= 0 || count < 1 || count > MAX_UNITS) return 0;
    acquire();
    int ok = 0;
    if (!suspended && !lookup(ctx, module)) {
        for (int i = 0; i < MAX_GROUPS; ++i) {
            generation *g = &groups[i];
            if (g->units) continue;
            g->units = calloc((size_t)count, sizeof(unit));
            if (!g->units) break;
            g->ctx = ctx;
            g->module = module;
            g->count = (int)count;
            g->head = -1;
            ok = 1;
            break;
        }
    }
    release();
    return ok;
}

int64_t cfjit_sched_wait(int64_t ctx, int64_t module, int64_t index) {
    int64_t result = -1;
    acquire();
    for (;;) {
        /* A cancellation can reclaim and reuse the slot while we sleep.
         * Coffee never reuses handle pairs, even after replacement. */
        generation *g = lookup(ctx, module);
        if (!g || module <= 0 || g->stopped || index < 0 || index >= g->count) break;
        if (g->state == FINISHED) {
            reap(g);
            continue;
        }
        if (g->units[index].state == COMPLETE) {
            result = g->units[index].result;
            break;
        }
        promote(g, (int)index);
        if (g->state == DORMANT) {
            /* The first demand skips thread startup and scheduler latency.
             * If background startup fails, later demands still make progress
             * through this same path, with the same cached diagnostics. */
            g->state = CALLER;
            compile_one(g, next_unit(g));
            dispatch_tail(g);
            continue;
        }
        sleep_locked();
    }
    release();
    return result;
}

static void stop_locked(int64_t ctx, int64_t module) {
    for (int i = 0; i < MAX_GROUPS; ++i) {
        generation *g = &groups[i];
        if (g->units && g->ctx == ctx && (!module || g->module == module)) g->stopped = 1;
    }
    notify();
}

int64_t cfjit_sched_stop(int64_t ctx, int64_t module) {
    acquire();
    stop_locked(ctx, module);
    release();
    return 0;
}

int64_t cfjit_sched_cancel(int64_t ctx, int64_t module) {
    acquire();
    stop_locked(ctx, module);
    generation *g;
    while ((g = lookup(ctx, module)) != NULL) {
        g->stopped = 1;
        if (g->state == CALLER || g->state == JOINING) {
            sleep_locked();
            continue;
        }
        if (g->state == ACTIVE || g->state == FINISHED) reap(g);
        free(g->units);
        memset(g, 0, sizeof(*g));
        notify();
    }
    release();
    return 0;
}

/* Fork already requires a single host thread. Pause every background scan
 * at a unit boundary and join it. The caller can materialize a pending
 * snapshot entry synchronously. Only the parent resumes. A portable
 * worker with a deadline polls here instead of waiting without a limit. */
int64_t cfjit_sched_pause(int64_t block) {
    acquire();
    suspended = 1;
    int ready = 1;
    for (int i = 0; i < MAX_GROUPS; ++i) {
        generation *g = &groups[i];
        if (g->state == FINISHED || (block && g->state == ACTIVE)) reap(g);
        if (g->state == ACTIVE || g->state == CALLER || g->state == JOINING) ready = 0;
    }
    release();
    return ready;
}

void cfjit_sched_resume(void) {
    acquire();
    suspended = 0;
    for (int i = 0; i < MAX_GROUPS; ++i) {
        generation *g = &groups[i];
        if (g->state == FINISHED) reap(g);
        if (g->state == DORMANT && g->completed) dispatch_tail(g);
    }
    release();
}
#endif
