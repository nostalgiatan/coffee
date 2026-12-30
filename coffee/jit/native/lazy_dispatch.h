/* Private to the platform gate. The scheduler holds integer handles only.
 * Coffee owns source bytes, code generation and publication. It can start
 * a generation under its registry lock, but waits, heats and joins outside it.
 * No worker enters Coffee holding the scheduler lock. */
#ifndef CFJIT_LAZY_DISPATCH_H
#define CFJIT_LAZY_DISPATCH_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_GROUPS = 16, MAX_UNITS = 1048576, BLOCK_UNITS = 256, STACK_BYTES = 32 * 1024 * 1024 };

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
static int64_t thread_cpu_ns(void) {
    FILETIME created, exited, kernel, user;
    ULARGE_INTEGER k, u;
    if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)) return -1;
    k.LowPart = kernel.dwLowDateTime;
    k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime;
    u.HighPart = user.dwHighDateTime;
    return (int64_t)((k.QuadPart + u.QuadPart) * 100);
}
#else
#include <pthread.h>
#include <time.h>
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
static int64_t thread_cpu_ns(void) {
#if defined(CLOCK_THREAD_CPUTIME_ID) || defined(__APPLE__)
    struct timespec t;
    if (!clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t))
        return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
#endif
    return -1;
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

/* A signed step may cross the entire generation. Keep the last two
 * repetitions of up to four steps. Cap noncontiguous callbacks so a
 * large budget still visits lower, unexamined IDs. */
enum { HISTORY_STEPS = 8, STRIDE_WINDOW = 8 };

typedef struct {
    int64_t ctx, module;
    unit **blocks;
    unit *local_blocks[4];
    unit first;
    int first_id;
#ifdef CFJIT_UNIT_CACHE_TOOL
    void *cache;
#endif
    int block_count;
    int count, completed, cursor, head, tail, stopped;
    int hot_head, hot_tail;
    int budget, speculative, hot, pack;
    int last_demand, hint, hints_left;
    int steps[HISTORY_STEPS], step_count, period;
    int retry, retry_end;
    int64_t cpu_ns;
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
        if (groups[i].blocks && groups[i].ctx == ctx && (!module || groups[i].module == module))
            return &groups[i];
    return NULL;
}

/* The index of a 100,000-unit module is about 3 KiB on a 64-bit host.
 * Cold units with no demand or prefetch need no queue or result record. */
static unit *unit_at(generation *g, int id, int create) {
    /* Keep the first demanded ID in the stable generation slot. A later
     * request in the same block must never move its result or queue links.
     * The scheduler lock serializes the initial claim and all lookups. */
    if (id == g->first_id) return &g->first;
    if (g->first_id < 0 && create) {
        g->first_id = id;
        return &g->first;
    }
    unit **block = &g->blocks[id / BLOCK_UNITS];
    if (!*block && create) *block = calloc(BLOCK_UNITS, sizeof(unit));
    return *block ? &(*block)[id % BLOCK_UNITS] : NULL;
}

/* Only distinct foreground misses train the scan. Hits and background
 * work never extend the history or refresh the prediction window. */
static void promote(generation *g, int id, unit *u) {
    if (u->state != PENDING) return;
    if (g->pack) {
        if (g->last_demand >= 0) {
            g->steps[g->step_count++ % HISTORY_STEPS] = id - g->last_demand;
            g->period = -1; /* Match only when the worker can speculate. */
        }
        g->last_demand = id;
    }
    u->state = DEMANDED;
    u->next = -1;
    if (g->head < 0) g->head = id;
    else unit_at(g, g->tail, 0)->next = id;
    g->tail = id;
}

static int forecast_step(const generation *g) {
    int phase = (STRIDE_WINDOW - g->hints_left) % g->period;
    return g->steps[(g->step_count - g->period + phase) % HISTORY_STEPS];
}

/* Two complete copies of a nonuniform pattern take precedence over a
 * constant suffix, e.g. +6,+1,+1 repeated across groups of three.
 * step_count never exceeds the number of roots in this generation. */
static void forecast(generation *g) {
    int n = g->step_count;
    g->period = 0;
    g->hint = -1;
    for (int p = 1; p <= HISTORY_STEPS / 2 && 2 * p <= n; ++p) {
        int i = n - p, varied = 0;
        for (; i < n; ++i) {
            int step = g->steps[i % HISTORY_STEPS];
            if (step != g->steps[(i - p) % HISTORY_STEPS]) break;
            if (step != g->steps[(n - 1) % HISTORY_STEPS]) varied = 1;
        }
        if (i != n) continue;
        if (p == 1) g->period = 1;
        if (varied) {
            g->period = p;
            break;
        }
    }
    if (g->period) {
        g->hints_left = STRIDE_WINDOW;
        g->hint = g->last_demand + forecast_step(g);
    }
}

static int has_work(const generation *g) {
    return g->head >= 0 || g->hot_head >= 0 ||
           (g->speculative < g->budget && g->completed < g->count);
}

/* Demand outranks a hot recompile, which outranks speculative cold work.
 * Negative callback IDs encode -(unit + 1), including unit zero. */
static int next_unit(generation *g) {
    if (g->head >= 0) {
        int id = g->head;
        g->head = unit_at(g, id, 0)->next;
        return id;
    }
    if (g->hot_head >= 0) {
        int id = g->hot_head;
        g->hot_head = unit_at(g, id, 0)->hot_next;
        return -1 - id;
    }
    /* Keep the sequential cursor at the first unexamined root. A hint
     * may jump across arbitrary gaps. A failed pack has already allocated
     * all of its unit records and must retry each still-pending member. */
    while (g->retry < g->retry_end) {
        int id = g->retry++;
        if (unit_at(g, id, 0)->state == PENDING) return id;
    }
    if (g->pack && g->period < 0) forecast(g);
    if (g->pack && g->hint >= 0 && g->hint < g->count) {
        unit *u = unit_at(g, g->hint, 1);
        if (u && u->state == PENDING) return g->hint;
        g->hint = -1;
    }
    while (g->cursor < g->count) {
        int id = g->cursor;
        unit *u = unit_at(g, id, 1);
        if (!u) {
            /* An optional scan must never prevent an explicit request
             * from retrying this block. Stop until a new budget is set. */
            g->budget = g->speculative;
            return MAX_UNITS;
        }
        ++g->cursor;
        if (u->state == PENDING) return id;
    }
    abort(); /* Only called with work available and no active compiler. */
}

/* Only independent, uncached roots without hot recompilation opt in.
 * Demand packs and budgeted prefetches never mix. */
void cfjit_sched_pack(int64_t ctx, int64_t module) {
    acquire();
    generation *g = lookup(ctx, module);
    if (module > 0 && g && g->state == DORMANT && !g->completed) g->pack = 1;
    release();
}

static int compile_pack(generation *g, int id, int speculative) {
    int first = id, last = id, n = 1;
    int predicted = speculative && id == g->hint;
    if (speculative) {
        int step = predicted ? forecast_step(g) : 1;
        /* Schedule a sparse run one root at a time. Advance under lock
         * before calling Coffee so a concurrent miss can replace the hint.
         * The worker rechecks demand, heat and budget between callbacks. */
        if (predicted && (g->period > 1 || (step != 1 && step != -1))) {
            --g->hints_left;
            g->hint = g->hints_left ? id + forecast_step(g) : -1;
            return 0;
        }
        g->hint = -1;
        while (n < 32 && n < g->budget - g->speculative) {
            int next = id + step * n;
            if (next < 0 || next >= g->count) break;
            unit *u = unit_at(g, next, 1);
            if (!u || u->state != PENDING) break;
            if (step < 0) first = next;
            ++n;
        }
    } else {
        /* next_unit already removed id. Consume only the contiguous FIFO
         * prefix, expanding at either end. Never wait or cross a gap.
         * Leave the original links intact until publication succeeds. */
        while (n < 32 && g->head >= 0) {
            if (g->head == first - 1) --first;
            else if (g->head != first + n) break;
            last = g->head;
            g->head = unit_at(g, last, 0)->next;
            ++n;
        }
    }
    if (n == 1) return 0;
    for (int i = 0; i < n; ++i) unit_at(g, first + i, 0)->state = COMPILING;
    release();
    int64_t rc = cfjit_materialize(g->ctx, g->module, first + (n - 1) * MAX_UNITS);
    acquire();
    if (rc) {
        /* No partial publication. Retry individually so that a bad body
         * never poisons a neighbour. Wake any demand waiting on the pack. */
        g->pack = 0;
        if (speculative) {
            g->retry = first;
            g->retry_end = first + n;
        } else {
            /* Restore original FIFO order ahead of arrivals during compilation. */
            unit_at(g, last, 0)->next = g->head;
            if (g->head < 0) g->tail = last;
            g->head = id;
        }
    } else {
        g->completed += n;
        if (speculative) {
            g->speculative += n;
            if (!predicted) g->cursor = first + n;
        }
    }
    for (int i = 0; i < n; ++i)
        unit_at(g, first + i, 0)->state = rc ? (speculative ? PENDING : DEMANDED) : COMPLETE;
    notify();
    return 1;
}

static void compile_one(generation *g, int id) {
    if (id == MAX_UNITS) return;
    unit *u = unit_at(g, id < 0 ? -1 - id : id, 0);
    int speculative = u->state == PENDING;
    if (g->pack && id >= 0 && (speculative || g->head >= 0) &&
        compile_pack(g, id, speculative)) return;
    if (id >= 0) u->state = COMPILING;
    else if (u->result) return;
    release();
    int64_t result = cfjit_materialize(g->ctx, g->module, id);
    acquire();
    /* Hot compilation is optional. Keep the cold result callable even if
     * optimization failed or the new image could not be published. */
    if (id < 0) {
        ++g->hot;
        return;
    }
    u->result = result;
    u->state = COMPLETE;
    g->speculative += speculative;
    ++g->completed;
    notify();
}

static WORKER_ENTRY compile_units(void *arg) {
    generation *g = arg;
    int64_t before = thread_cpu_ns();
    acquire();
    while (!suspended && !g->stopped && has_work(g)) {
        compile_one(g, next_unit(g));
        int64_t now = thread_cpu_ns();
        if (before < 0 || now < before) g->cpu_ns = -1;
        else if (g->cpu_ns >= 0) g->cpu_ns += now - before;
        before = now;
    }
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
    if (!suspended && !g->stopped && g->state == DORMANT && g->head < 0 && has_work(g) &&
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

static int dispatch_tail(generation *g) {
    if (g->stopped || !has_work(g)) {
        g->state = JOINED;
        return 0;
    }
    g->state = DORMANT;
    /* Waiting callers can take the demand FIFO immediately. Do not turn
     * a foreground miss into a timer or thread startup dependency. */
    if (suspended || g->head >= 0) return 0;
#ifdef _WIN32
    if (g->hot_head < 0 && defer_worker(g)) return 0;
#endif
    if (!launch(&g->thread, compile_units, g)) return -6;
    g->state = ACTIVE;
    return 0;
}

int64_t cfjit_sched_start(int64_t ctx, int64_t module, int64_t count) {
    if (ctx <= 0 || module <= 0 || count < 1 || count > MAX_UNITS) return 0;
    acquire();
    int ok = 0;
    if (!suspended && !lookup(ctx, module)) {
        for (int i = 0; i < MAX_GROUPS; ++i) {
            generation *g = &groups[i];
            if (g->blocks) continue;
            int blocks = ((int)count + BLOCK_UNITS - 1) / BLOCK_UNITS;
            g->blocks = (size_t)blocks <= sizeof g->local_blocks / sizeof *g->local_blocks
                      ? g->local_blocks : calloc((size_t)blocks, sizeof(unit *));
            if (!g->blocks) break;
            g->first_id = -1;
            g->block_count = blocks;
            g->ctx = ctx;
            g->module = module;
            g->count = (int)count;
            g->head = -1;
            g->hot_head = -1;
            g->last_demand = g->hint = -1;
            ok = 1;
            break;
        }
    }
    release();
    return ok;
}

/* Lifetime cap, not a refill. A change to zero prevents the next speculative
 * unit from starting, leaving demand, hot work and the active unit alone.
 * Like wait and heat, configure outside the registry lock. */
int64_t cfjit_sched_budget(int64_t ctx, int64_t module, int64_t units) {
    if (module <= 0 || units < 0 || units > MAX_UNITS) return -1;
    int64_t result = -1;
    acquire();
    for (;;) {
        generation *g = lookup(ctx, module);
        if (!g || g->stopped) break;
        if (g->state == FINISHED) {
            reap(g);
            continue;
        }
        if (g->state == JOINING) {
            sleep_locked();
            continue;
        }
        g->budget = (int)units;
        result = 0;
        if (g->completed && (g->state == DORMANT || g->state == JOINED))
            result = dispatch_tail(g);
        break;
    }
    release();
    return result;
}

/* Count completed callbacks, including failures. CPU is cumulative worker
 * time through the last completed unit, never wall time or caller time. */
int64_t cfjit_sched_stats(int64_t ctx, int64_t module, void *out) {
    if (module <= 0 || !out) return -1;
    acquire();
    generation *g = lookup(ctx, module);
    if (!g || g->stopped) {
        release();
        return -1;
    }
    int64_t values[] = {g->cpu_ns, g->completed - g->speculative, g->hot, g->speculative};
    release();
    memcpy(out, values, sizeof values);
    return 0;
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
        unit *u = unit_at(g, (int)index, 1);
        if (!u) {
            result = -6;
            break;
        }
        if (u->state == COMPLETE) {
            result = u->result;
            break;
        }
        promote(g, (int)index, u);
        if (g->state == DORMANT || g->state == JOINED) {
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
        unit *u = unit_at(g, (int)index, 0);
        if (!u || (u->state != COMPILING && (u->state != COMPLETE || u->result))) break;
        result = 0;
        if (suspended) break;
        if (u->heated) {
            /* A previous asynchronous launch may have failed after the
             * request was queued by a still-running cold callback. */
            if (g->state == DORMANT && g->hot_head >= 0) result = dispatch_tail(g);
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
        if ((g->state == DORMANT || g->state == JOINED) && g->head < 0) {
            if (!launch(&g->thread, compile_units, g)) {
                result = -6;
                break;
            }
            g->state = ACTIVE;
        }
        u->heated = 1;
        u->hot_next = -1;
        if (g->hot_head < 0) g->hot_head = (int)index;
        else unit_at(g, g->hot_tail, 0)->hot_next = (int)index;
        g->hot_tail = (int)index;
        result = 1;
        break;
    }
    release();
    return result;
}

static void stop_locked(int64_t ctx, int64_t module) {
    /* Stop may precede cancel under the registry lock. Wake demand waiters
     * only on a transition. Join and slot reclamation signal separately. */
    int newly_stopped = 0;
    for (int i = 0; i < MAX_GROUPS; ++i) {
        generation *g = &groups[i];
        if (!g->blocks || g->ctx != ctx || (module && g->module != module)) continue;
        if (!g->stopped) {
            g->stopped = 1;
            newly_stopped = 1;
        }
        if (module) break; /* A nonzero handle pair is unique. */
    }
    if (newly_stopped) notify();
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
        for (int i = 0; i < g->block_count; ++i) free(g->blocks[i]);
#ifdef CFJIT_UNIT_CACHE_TOOL
        free(g->cache);
#endif
        if (g->blocks != g->local_blocks) free(g->blocks);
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
