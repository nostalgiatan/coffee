/* Private to the platform gate. The scheduler holds integer handles only.
 * Coffee owns source bytes, code generation and publication. It can start
 * a generation under its registry lock, but waits, heats and joins outside it.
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
    int heated, hot_next;
} unit;

typedef struct {
    int64_t ctx, module;
    unit *units;
    int count, completed, cursor, head, tail, stopped;
    int hot_head, hot_tail;
    enum { DORMANT, CALLER, ACTIVE, FINISHED, JOINING, JOINED } state;
    worker_handle thread;
#ifdef _WIN32
    HANDLE timer;
    PTP_WAIT wake;
    int elapsed;
#endif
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

static int has_work(const generation *g) {
    return g->completed < g->count || g->hot_head >= 0;
}

/* Demand outranks a hot recompile, which outranks speculative cold work.
 * Negative callback IDs encode -(unit + 1), including unit zero. */
static int next_unit(generation *g) {
    if (g->head >= 0) {
        int id = g->head;
        g->head = g->units[id].next;
        return id;
    }
    if (g->hot_head >= 0) {
        int id = g->hot_head;
        g->hot_head = g->units[id].hot_next;
        return -1 - id;
    }
    while (g->cursor < g->count) {
        int id = g->cursor++;
        if (g->units[id].state == PENDING) return id;
    }
    abort(); /* Only called with work available and no active compiler. */
}

static void compile_one(generation *g, int id) {
    if (id >= 0) g->units[id].state = COMPILING;
    else if (g->units[-1 - id].result) return;
    release();
    int64_t result = cfjit_materialize(g->ctx, g->module, id);
    acquire();
    /* Hot compilation is optional. Keep the cold result callable even if
     * optimization failed or the new image could not be published. */
    if (id < 0) return;
    g->units[id].result = result;
    g->units[id].state = COMPLETE;
    ++g->completed;
    notify();
}

static WORKER_ENTRY compile_units(void *arg) {
    generation *g = arg;
    acquire();
    while (!suspended && !g->stopped && has_work(g))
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
    g->state = g->stopped || !has_work(g) ? JOINED : DORMANT;
    notify();
}

#ifdef _WIN32
/* MinGW and older SDKs may not define the Windows 10 timer flag. Hosts
 * without this timer mode use the ordinary immediate worker path. */
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

/* Windows commits a large compiler stack on thread creation. Allow a
 * short-lived module to close without starting that thread. The pool
 * callback only launches the dedicated worker, never entering Coffee.
 * Demands keep running on their callers even if the pool is saturated. */
static void CALLBACK wake_worker(PTP_CALLBACK_INSTANCE instance, void *arg,
                                 PTP_WAIT wait, TP_WAIT_RESULT result) {
    (void)instance;
    (void)wait;
    (void)result;
    generation *g = arg;
    acquire();
    g->elapsed = 1;
    if (!suspended && !g->stopped && g->state == DORMANT &&
        launch(&g->thread, compile_units, g)) g->state = ACTIVE;
    release();
}

static int defer_worker(generation *g) {
    if (g->elapsed) return 0;
    if (g->wake) return 1; /* Later demands never reset the deadline. */
    g->timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                      TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (!g->timer) return 0;
    LARGE_INTEGER due;
    due.QuadPart = -10000; /* One millisecond relative, in 100 ns ticks. */
    if (SetWaitableTimer(g->timer, &due, 0, NULL, NULL, FALSE))
        g->wake = CreateThreadpoolWait(wake_worker, g, NULL);
    if (!g->wake) {
        CloseHandle(g->timer);
        g->timer = NULL;
        return 0;
    }
    SetThreadpoolWait(g->wake, g->timer, NULL);
    return 1;
}

/* A callback may already be waiting for the scheduler lock. The generation
 * is stopped and stays reserved until both the callback and worker exit. */
static void drain_wake(generation *g) {
    if (!g->wake) return;
    g->state = JOINING;
    release();
    SetThreadpoolWait(g->wake, NULL, NULL);
    WaitForThreadpoolWaitCallbacks(g->wake, TRUE);
    CloseThreadpoolWait(g->wake);
    if (!CloseHandle(g->timer)) abort();
    acquire();
}
#endif

static void dispatch_tail(generation *g) {
    if (g->stopped || !has_work(g)) {
        g->state = JOINED;
        return;
    }
    g->state = DORMANT;
    if (suspended) return;
#ifdef _WIN32
    if (g->hot_head < 0 && defer_worker(g)) return;
#endif
    if (launch(&g->thread, compile_units, g)) g->state = ACTIVE;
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
            g->hot_head = -1;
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

/* Called without the Coffee registry lock. A published entry may already
 * be executing before its cold callback has returned to the scheduler.
 * The same worker finishes that callback before processing the hot FIFO.
 * No wait for code generation here, only for an exited thread's join. */
int64_t cfjit_sched_heat(int64_t ctx, int64_t module, int64_t index) {
    int64_t result = -1;
    acquire();
    for (;;) {
        result = -1;
        generation *g = lookup(ctx, module);
        if (!g || module <= 0 || g->stopped || index < 0 || index >= g->count) break;
        unit *u = &g->units[index];
        if (u->state != COMPILING && (u->state != COMPLETE || u->result)) break;
        result = 0;
        if (suspended) break;
        if (u->heated) {
            /* A previous asynchronous launch may have failed after the
             * request was queued by a still-running cold callback. */
            if (g->state == DORMANT && g->hot_head >= 0) {
                dispatch_tail(g);
                if (g->state == DORMANT) result = -6;
            }
            break;
        }
        if (g->state == FINISHED) {
            reap(g);
            continue;
        }
        if (g->state == JOINING) {
            sleep_locked();
            continue;
        }
        if (g->state == DORMANT || g->state == JOINED) {
            if (!launch(&g->thread, compile_units, g)) {
                result = -6;
                break;
            }
            g->state = ACTIVE;
        }
        u->heated = 1;
        u->hot_next = -1;
        if (g->hot_head < 0) g->hot_head = (int)index;
        else g->units[g->hot_tail].hot_next = (int)index;
        g->hot_tail = (int)index;
        result = 1;
        break;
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
#ifdef _WIN32
        drain_wake(g);
#endif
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
