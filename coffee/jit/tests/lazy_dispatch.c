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
/* Hold the one-shot timer until explicitly signaled, or fail arming it.
 * The worker and timer callbacks still run on real system threads. */
enum { NORMAL_TIMER, HELD_TIMER, FAILED_TIMER };
static int timer_mode;
static BOOL arm_test_timer(HANDLE timer, const LARGE_INTEGER *due) {
    LARGE_INTEGER interval = *due;
    if (timer_mode == FAILED_TIMER) return FALSE;
    if (timer_mode == HELD_TIMER) interval.QuadPart = -300000000LL;
    return SetWaitableTimer(timer, &interval, 0, NULL, NULL, FALSE);
}
#define SetWaitableTimer(timer, due, ...) arm_test_timer(timer, due)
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
/* Count real broadcasts under schedule_lock. The assertions below use
 * dormant generations so there are no asynchronous producers. */
static unsigned broadcasts;
#ifdef _WIN32
#define WakeAllConditionVariable(cv) (++broadcasts, WakeAllConditionVariable(cv))
#else
#define pthread_cond_broadcast(cv) (++broadcasts, pthread_cond_broadcast(cv))
#endif
#include "../native/lazy_dispatch.h"
#ifdef _WIN32
#undef SetWaitableTimer
#undef WakeAllConditionVariable
#else
#undef pthread_cond_broadcast
#endif

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "lazy_dispatch:%d: %s\n", __LINE__, #c); exit(1); } } while (0)

static int parked, block_at, count, order[16];
static thread_id threads[16];

int64_t cfjit_materialize(int64_t ctx, int64_t module, int64_t id) {
    CHECK(ctx == 42 && module > 0);
    acquire();  /* Would deadlock if the scheduler called us under its lock. */
    if (module == 101) {
        CHECK(id == count);
        ++count;
        release();
        return 0;
    }
    CHECK(count < 16);
    order[count] = (int)id;
    threads[count++] = current_thread();
    if (id == block_at) {
        parked = 1;
        while (parked) sleep_locked();
    }
    release();
    return id == 5 || id == -4 || (module == 104 && id >= MAX_UNITS) ? -4 : 0;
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
        unit *u = id >= 0 ? unit_at(g, id, 0) : NULL;
        int ready = id == -3 ? g->state == FINISHED || g->state == JOINED :
                    id == -2 ? g->state == JOINING :
                    id == -1 ? parked : u && u->state == DEMANDED;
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

static void check_stats(int module, int requests, int hot, int speculative) {
    int64_t values[4] = {-2, -2, -2, -2};
    CHECK(!cfjit_sched_stats(42, module, values));
    CHECK(values[0] >= -1 && values[1] == requests && values[2] == hot && values[3] == speculative);
}

static void pack_budget(void) {
    count = 0;
    block_at = 31 * MAX_UNITS;
    CHECK(cfjit_sched_start(42, 103, 70));
    cfjit_sched_pack(42, 103);
    CHECK(!cfjit_sched_wait(42, 103, 69));
    CHECK(!cfjit_sched_budget(42, 103, 40));
    await_state(103, -1);
    CHECK(!cfjit_sched_budget(42, 103, 0));
    request r;
    submit(&r, 103, 50);
    await_state(103, 50);
    resume_compiler();
    finish(&r, 0);
    await_state(103, -3);
    check_stats(103, 2, 0, 32);
    CHECK(count == 3 && order[0] == 69 && order[1] == block_at && order[2] == 50);
    CHECK(!cfjit_sched_budget(42, 103, 40));
    await_state(103, -3);
    check_stats(103, 2, 0, 40);
    CHECK(count == 4 && order[3] == 7 * MAX_UNITS + 32);
    CHECK(!cfjit_sched_wait(42, 103, 39) && count == 4);
    CHECK(!cfjit_sched_cancel(42, 103));

    /* A failed multi-entry compilation is retried with isolated results. */
    count = 0;
    CHECK(cfjit_sched_start(42, 104, 10));
    cfjit_sched_pack(42, 104);
    CHECK(!cfjit_sched_wait(42, 104, 9));
    CHECK(!cfjit_sched_budget(42, 104, 7));
    await_state(104, -3);
    CHECK(count == 9 && order[1] == 6 * MAX_UNITS);
    CHECK(cfjit_sched_wait(42, 104, 5) == -4);
    CHECK(!cfjit_sched_wait(42, 104, 6));
    check_stats(104, 1, 0, 7);
    CHECK(!cfjit_sched_cancel(42, 104));
}

static void pack_demand(void) {
    /* Hold the background compiler so that both directions are queued.
     * A gap ends a pack even when its other side is already demanded. */
    count = 0;
    block_at = 0;
    CHECK(cfjit_sched_start(42, 105, 300));
    cfjit_sched_pack(42, 105);
    CHECK(!cfjit_sched_budget(42, 105, 1));
    CHECK(!cfjit_sched_wait(42, 105, 299));
    await_state(105, -1);
    request queued[5];
    int ids[] = {255, 256, 22, 21, 20};
    for (int i = 0; i < 5; ++i) {
        submit(&queued[i], 105, ids[i]);
        await_state(105, ids[i]);
    }
    resume_compiler();
    for (int i = 0; i < 5; ++i) finish(&queued[i], 0);
    await_state(105, -3);
    check_stats(105, 6, 0, 1);
    int expected[] = {299, 0, MAX_UNITS + 255, 2 * MAX_UNITS + 20};
    CHECK(count == 4 && !memcmp(order, expected, sizeof expected));
    CHECK(!cfjit_sched_wait(42, 105, 23) && count == 5 && order[4] == 23);
    CHECK(!cfjit_sched_cancel(42, 105));

    /* A failed caller pack must restore the original queue ahead of
     * arrivals, keep per-root errors and leave the zero budget untouched. */
    count = 0;
    CHECK(cfjit_sched_start(42, 104, 10));
    cfjit_sched_pack(42, 104);
    request initial;
    submit(&initial, 104, 0);
    await_state(104, -1);
    for (int i = 0; i < 3; ++i) {
        submit(&queued[i], 104, 6 - i);
        await_state(104, 6 - i);
    }
    acquire();
    block_at = 2 * MAX_UNITS + 4;
    release();
    resume_compiler();
    await_state(104, -1);
    submit(&queued[3], 104, 9);
    await_state(104, 9);
    submit(&queued[4], 104, 5);
    resume_compiler();
    finish(&initial, 0);
    for (int i = 0; i < 5; ++i) finish(&queued[i], i == 1 || i == 4 ? -4 : 0);
    int retry[] = {0, 2 * MAX_UNITS + 4, 6, 5, 4, 9};
    CHECK(count == 6 && !memcmp(order, retry, sizeof retry));
    check_stats(104, 5, 0, 0);
    CHECK(!cfjit_sched_cancel(42, 104));

    /* Seed a long FIFO without allocating 33 compiler thread stacks. */
    count = 0;
    block_at = -1;
    CHECK(cfjit_sched_start(42, 106, 33));
    cfjit_sched_pack(42, 106);
    acquire();
    generation *g = lookup(42, 106);
    for (int i = 0; i < 32; ++i) promote(g, i, unit_at(g, i, 1));
    release();
    CHECK(!cfjit_sched_wait(42, 106, 32));
    CHECK(count == 2 && order[0] == 31 * MAX_UNITS && order[1] == 32);
    check_stats(106, 33, 0, 0);
    CHECK(!cfjit_sched_cancel(42, 106));
}

static void learned_prefetch(void) {
    /* Learn across the sparse block boundary in both directions.
     * A duplicate wait adds no history. No budget means no prediction
     * may materialize, and a later cap increase resumes at the first hole. */
    block_at = -100;
    for (int step = -1; step <= 1; step += 2) {
        count = 0;
        int module = 110 + step;
        int start = step > 0 ? 251 : 260;
        CHECK(cfjit_sched_start(42, module, 300));
        cfjit_sched_pack(42, module);
        for (int i = 0; i < 3; ++i) {
            CHECK(!cfjit_sched_wait(42, module, start + i * step));
            CHECK(!cfjit_sched_wait(42, module, start + i * step));
        }
        CHECK(count == 3);
        check_stats(module, 3, 0, 0);
        CHECK(!cfjit_sched_budget(42, module, 4));
        await_state(module, -3);
        CHECK(count == 4 && order[3] == 3 * MAX_UNITS + 254);
        for (int i = 254; i < 258; ++i) CHECK(!cfjit_sched_wait(42, module, i));
        check_stats(module, 3, 0, 4);
        CHECK(!cfjit_sched_budget(42, module, 6));
        await_state(module, -3);
        CHECK(count == 5 && order[4] == MAX_UNITS);
        CHECK(!cfjit_sched_cancel(42, module));
    }

    /* A larger stride leaves neighbors cold. A changed stride invalidates
     * the remaining predictions before the next grant. */
    count = 0;
    CHECK(cfjit_sched_start(42, 112, 40));
    cfjit_sched_pack(42, 112);
    for (int i = 9; i <= 15; i += 3) CHECK(!cfjit_sched_wait(42, 112, i));
    CHECK(!cfjit_sched_budget(42, 112, 3));
    await_state(112, -3);
    CHECK(count == 6 && order[3] == 18 && order[4] == 21 && order[5] == 24);
    CHECK(!cfjit_sched_wait(42, 112, 19) && order[6] == 19);
    CHECK(!cfjit_sched_wait(42, 112, 23));
    CHECK(!cfjit_sched_wait(42, 112, 31));
    CHECK(!cfjit_sched_budget(42, 112, 4));
    await_state(112, -3);
    CHECK(count == 10 && order[9] == 0);
    check_stats(112, 6, 0, 4);
    CHECK(!cfjit_sched_cancel(42, 112));

    /* A failed predicted pack is retried individually, including the
     * failing body. The next grant still covers holes before the pack. */
    count = 0;
    CHECK(cfjit_sched_start(42, 104, 12));
    cfjit_sched_pack(42, 104);
    for (int i = 10; i >= 8; --i) CHECK(!cfjit_sched_wait(42, 104, i));
    CHECK(!cfjit_sched_budget(42, 104, 3));
    await_state(104, -3);
    CHECK(cfjit_sched_wait(42, 104, 5) == -4);
    CHECK(!cfjit_sched_budget(42, 104, 4));
    await_state(104, -3);
    int expected[] = {10, 9, 8, 2 * MAX_UNITS + 5, 5, 6, 7, 0};
    CHECK(count == 8 && !memcmp(order, expected, sizeof expected));
    check_stats(104, 3, 0, 4);
    CHECK(!cfjit_sched_cancel(42, 104));
}

static void sparse_prefetch(void) {
    /* Reach across sparse block boundaries in either direction. A hit
     * must not retrain, consume budget or reset the prediction window. */
    block_at = -100;
    for (int step = -257; step <= 257; step += 514) {
        count = 0;
        int start = step < 0 ? 4095 : 1;
        CHECK(cfjit_sched_start(42, 113, 4096));
        cfjit_sched_pack(42, 113);
        for (int i = 0; i < 3; ++i)
            CHECK(!cfjit_sched_wait(42, 113, start + step * i));
        check_stats(113, 3, 0, 0);
        CHECK(!cfjit_sched_budget(42, 113, 2));
        await_state(113, -3);
        CHECK(!cfjit_sched_budget(42, 113, 0));
        CHECK(!cfjit_sched_wait(42, 113, start + step * 3));
        CHECK(!cfjit_sched_wait(42, 113, start));
        check_stats(113, 3, 0, 2);
        CHECK(!cfjit_sched_budget(42, 113, STRIDE_WINDOW + 1));
        await_state(113, -3);
        CHECK(count == 4 + STRIDE_WINDOW);
        for (int i = 0; i < count - 1; ++i) CHECK(order[i] == start + step * i);
        CHECK(order[count - 1] == 0);
        check_stats(113, 3, 0, STRIDE_WINDOW + 1);
        CHECK(!cfjit_sched_cancel(42, 113));
    }

    /* A failed prediction caches its own error. The next root can still
     * succeed and the negative next ID must fall back to the cursor. */
    count = 0;
    CHECK(cfjit_sched_start(42, 114, 16));
    cfjit_sched_pack(42, 114);
    for (int i = 14; i >= 8; i -= 3) CHECK(!cfjit_sched_wait(42, 114, i));
    CHECK(!cfjit_sched_budget(42, 114, 3));
    await_state(114, -3);
    CHECK(cfjit_sched_wait(42, 114, 5) == -4);
    CHECK(!cfjit_sched_wait(42, 114, 2));
    int expected[] = {14, 11, 8, 5, 2, 0};
    CHECK(count == 6 && !memcmp(order, expected, sizeof expected));
    check_stats(114, 3, 0, 3);
    CHECK(!cfjit_sched_cancel(42, 114));

    /* A ready entry ends a run without charging budget or skipping
     * lower IDs. A forecast beyond the final sparse block must stop. */
    count = 0;
    CHECK(cfjit_sched_start(42, 116, MAX_UNITS));
    cfjit_sched_pack(42, 116);
    CHECK(!cfjit_sched_wait(42, 116, 44));
    for (int i = 16; i <= 30; i += 7) CHECK(!cfjit_sched_wait(42, 116, i));
    CHECK(!cfjit_sched_budget(42, 116, 2));
    await_state(116, -3);
    CHECK(count == 6 && order[4] == 37 && order[5] == 0);
    for (int i = MAX_UNITS - 8; i < MAX_UNITS - 2; i += 2)
        CHECK(!cfjit_sched_wait(42, 116, i));
    CHECK(!cfjit_sched_budget(42, 116, 4));
    await_state(116, -3);
    CHECK(count == 11 && order[9] == MAX_UNITS - 2 && order[10] == 1);
    check_stats(116, 7, 0, 4);
    CHECK(!cfjit_sched_cancel(42, 116));

    /* Foreground requests and heat overtake the outstanding prediction.
     * Lowering the cap does not cancel an active callback. The new miss
     * supersedes the old stride even if that callback has yet to return. */
    count = 0;
    block_at = 21;
    CHECK(cfjit_sched_start(42, 115, 64));
    cfjit_sched_pack(42, 115);
    for (int i = 12; i <= 18; i += 3) CHECK(!cfjit_sched_wait(42, 115, i));
    CHECK(!cfjit_sched_budget(42, 115, 8));
    await_state(115, -1);
    CHECK(cfjit_sched_heat(42, 115, 12) == 1);
    request r;
    submit(&r, 115, 50);
    await_state(115, 50);
    CHECK(!cfjit_sched_budget(42, 115, 0));
    resume_compiler();
    finish(&r, 0);
    await_state(115, -3);
    check_stats(115, 4, 1, 1);
    CHECK(!cfjit_sched_budget(42, 115, 2));
    await_state(115, -3);
    int resumed[] = {12, 15, 18, 21, 50, -13, 0};
    CHECK(count == 7 && !memcmp(order, resumed, sizeof resumed));
    check_stats(115, 4, 1, 2);
    CHECK(!cfjit_sched_cancel(42, 115));
}

static void periodic_prefetch(void) {
    /* Repeated signed deltas cross blocks and wrap the history ring.
     * An adjacent step inside a pattern must not trigger a whole pack. */
    static const int steps[][4] = {
        {1, 7}, {11, -4, 2}, {6, 1, 1}, {-19, 5, -1, 3}
    };
    static const int periods[] = {2, 3, 3, 4};
    block_at = -100;
    for (int k = 0; k < 4; ++k) {
        count = 0;
        CHECK(cfjit_sched_start(42, 117, 512));
        cfjit_sched_pack(42, 117);
        CHECK(!cfjit_sched_wait(42, 117, 42));
        CHECK(!cfjit_sched_wait(42, 117, 197));
        int id = 256, p = periods[k], demands = 3 + 2 * p;
        CHECK(!cfjit_sched_wait(42, 117, id));
        for (int i = 0; i < 2 * p; ++i) {
            id += steps[k][i % p];
            CHECK(!cfjit_sched_wait(42, 117, id));
            CHECK(!cfjit_sched_wait(42, 117, 42));
        }
        check_stats(117, demands, 0, 0);
        CHECK(!cfjit_sched_budget(42, 117, 1));
        await_state(117, -3);
        CHECK(!cfjit_sched_budget(42, 117, 0));
        CHECK(!cfjit_sched_wait(42, 117, id + steps[k][0]));
        check_stats(117, demands, 0, 1);
        CHECK(!cfjit_sched_budget(42, 117, 4));
        await_state(117, -3);
        CHECK(count == demands + 4);
        for (int i = 0; i < 4; ++i) {
            id += steps[k][i % p];
            CHECK(order[demands + i] == id);
            CHECK(!cfjit_sched_wait(42, 117, id));
        }
        check_stats(117, demands, 0, 4);
        CHECK(!cfjit_sched_cancel(42, 117));
    }

    /* A partial repeat is insufficient. Reusing a slot does not inherit
     * either the old history or its partially spent window. */
    count = 0;
    CHECK(cfjit_sched_start(42, 118, 64));
    cfjit_sched_pack(42, 118);
    int partial[] = {27, 30, 39, 42};
    for (int i = 0; i < 4; ++i) CHECK(!cfjit_sched_wait(42, 118, partial[i]));
    CHECK(!cfjit_sched_budget(42, 118, 1));
    await_state(118, -3);
    CHECK(count == 5 && order[4] == 0);
    CHECK(!cfjit_sched_cancel(42, 118));

    /* The normal scan resumes after the bounded forecast. */
    count = 0;
    CHECK(cfjit_sched_start(42, 119, 1024));
    cfjit_sched_pack(42, 119);
    for (int i = 0; i < 5; ++i)
        CHECK(!cfjit_sched_wait(42, 119, 32 + 9 * (i / 2) + (i % 2)));
    CHECK(!cfjit_sched_budget(42, 119, STRIDE_WINDOW + 1));
    await_state(119, -3);
    CHECK(count == 6 + STRIDE_WINDOW && order[count - 1] == 0);
    for (int i = 5; i < count - 1; ++i) CHECK(order[i] == 32 + 9 * (i / 2) + (i % 2));
    check_stats(119, 5, 0, STRIDE_WINDOW + 1);
    CHECK(!cfjit_sched_cancel(42, 119));
}

static void first_demand(void) {
    count = 0;
    block_at = -1;
    CHECK(cfjit_sched_start(42, 120, BLOCK_UNITS + 1));
    generation *g = lookup(42, 120);
    CHECK(g && g->blocks == g->local_blocks && !unit_at(g, 5, 0));
    CHECK(cfjit_sched_wait(42, 120, 5) == -4);
    CHECK(!g->blocks[0] && !g->blocks[1]);
    /* The first failed unit keeps its cached error after its neighbour
     * has materialized a normal sparse block and after a block crossing. */
    CHECK(!cfjit_sched_wait(42, 120, 6));
    CHECK(!cfjit_sched_wait(42, 120, BLOCK_UNITS));
    CHECK(cfjit_sched_wait(42, 120, 5) == -4 && count == 3);
    CHECK(!cfjit_sched_cancel(42, 120));
    CHECK(cfjit_sched_start(42, 121, 1));
    CHECK(!cfjit_sched_wait(42, 121, 0) && count == 4);
    CHECK(!cfjit_sched_cancel(42, 121));
}

static void scale_and_budget(void) {
    count = 0;
    block_at = 0;
    int64_t stats[4] = {-1, -1, -1, -1};
    CHECK(cfjit_sched_start(42, 100, MAX_UNITS));
    CHECK(cfjit_sched_budget(42, 100, -1) == -1);
    CHECK(cfjit_sched_budget(42, 100, MAX_UNITS + 1) == -1);
    CHECK(cfjit_sched_stats(42, 100, NULL) == -1);
    CHECK(!cfjit_sched_wait(42, 100, MAX_UNITS - 1));
    CHECK(!cfjit_sched_wait(42, 100, MAX_UNITS - 1));
    CHECK(!cfjit_sched_stats(42, 100, stats));
    CHECK(!stats[0] && stats[1] == 1 && !stats[2] && !stats[3]);
    generation *g = lookup(42, 100);
    CHECK(g && g->state == JOINED && count == 1);
    for (int i = 0; i < g->block_count; ++i) CHECK(!g->blocks[i]);
#ifdef _WIN32
    CHECK(!g->wake && !g->timer);
#endif
    /* Zero prefetch must not suppress hot work. */
    CHECK(cfjit_sched_heat(42, 100, MAX_UNITS - 1) == 1);
    await_state(100, -3);
    CHECK(count == 2 && order[1] == -MAX_UNITS);
    check_stats(100, 1, 1, 0);

    CHECK(!cfjit_sched_budget(42, 100, 4));
    await_state(100, -1);
    check_stats(100, 1, 1, 0);  /* The parked unit is not complete yet. */
    CHECK(!cfjit_sched_budget(42, 100, 0));
    request r;
    submit(&r, 100, 100000);
    await_state(100, 100000);
    resume_compiler();
    finish(&r, 0);
    await_state(100, -3);
    check_stats(100, 2, 1, 1);
    CHECK(count == 4 && order[2] == 0 && order[3] == 100000);

    /* Raising the cap to the amount already spent must not refill it. */
    CHECK(!cfjit_sched_budget(42, 100, 1));
    CHECK(!cfjit_sched_wait(42, 100, 2));
    CHECK(count == 5 && order[4] == 2);
    CHECK(!cfjit_sched_budget(42, 100, 3));
    await_state(100, -3);
    CHECK(count == 7 && order[5] == 1 && order[6] == 3);
    check_stats(100, 3, 1, 3);
    CHECK(!cfjit_sched_stop(42, 100));
    CHECK(cfjit_sched_budget(42, 100, 4) == -1);
    CHECK(cfjit_sched_stats(42, 100, stats) == -1 && stats[1] == 1);
    CHECK(!cfjit_sched_cancel(42, 100));

    /* Cover every page boundary including the final short block. */
    count = 0;
    CHECK(cfjit_sched_start(42, 101, 100003));
    cfjit_sched_pack(42, 101);
    for (int i = 0; i < 100003; ++i) CHECK(!cfjit_sched_wait(42, 101, i));
    CHECK(count == 100003);
    check_stats(101, 100003, 0, 0);
    CHECK(!cfjit_sched_cancel(42, 101));
}

static void demand(void) {
    request a, b, c;
    count = 0;
    block_at = 0;
    CHECK(cfjit_sched_start(42, 50, 7));
    CHECK(!cfjit_sched_budget(42, 50, 4));
    check_stats(50, 0, 0, 0);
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
    CHECK(cfjit_sched_heat(42, 50, 5) == -1);
    CHECK(!cfjit_sched_wait(42, 50, 3));
    check_stats(50, 3, 0, 4);
    CHECK(!cfjit_sched_cancel(42, 50));
    int expected[] = {4, 0, 5, 6, 1, 2, 3};
    CHECK(count == 7 && !memcmp(order, expected, sizeof expected));
}

static void hot_units(void) {
    request waiting, cancel;
    /* A one-unit module has no speculative tail. A hot request can still
     * arrive between cold publication and return to the original caller. */
    count = 0;
    block_at = 0;
    CHECK(cfjit_sched_start(42, 89, 1));
    submit(&waiting, 89, 0);
    await_state(89, -1);
    CHECK(cfjit_sched_heat(42, 89, 0) == 1);
    CHECK(!cfjit_sched_heat(42, 89, 0));
    resume_compiler();
    finish(&waiting, 0);
    await_state(89, -3);
    CHECK(!cfjit_sched_cancel(42, 89));
    CHECK(count == 2 && order[0] == 0 && order[1] == -1);

    count = 0;
    block_at = 0;
    CHECK(cfjit_sched_start(42, 90, 5));
    CHECK(!cfjit_sched_budget(42, 90, 3));
    CHECK(cfjit_sched_heat(42, 90, 0) == -1);
    CHECK(!cfjit_sched_wait(42, 90, 2));
    await_state(90, -1);
    CHECK(cfjit_sched_heat(42, 90, 2) == 1);
    CHECK(!cfjit_sched_heat(42, 90, 2));
    CHECK(cfjit_sched_heat(42, 90, 0) == 1); /* Cold publication still in flight. */
    submit(&waiting, 90, 4);
    await_state(90, 4);
    resume_compiler();
    finish(&waiting, 0);
    await_state(90, -3);
    int expected[] = {2, 0, 4, -3, -1, 1, 3};
    CHECK(count == 7 && !memcmp(order, expected, sizeof expected));

    /* A finished thread may be unjoined or already joined. Both cases
     * must allow another hot unit. Failure leaves the cold result usable. */
    CHECK(cfjit_sched_heat(42, 90, 3) == 1);
    await_state(90, -3);
    CHECK(!cfjit_sched_wait(42, 90, 3));
    CHECK(!cfjit_sched_heat(42, 90, 3));
    CHECK(count == 8 && order[7] == -4);
    check_stats(90, 2, 3, 3);
    block_at = -5;
    CHECK(cfjit_sched_heat(42, 90, 4) == 1);
    await_state(90, -1);
    CHECK(!cfjit_sched_wait(42, 90, 4)); /* Never wait for hot code. */
    CHECK(!cfjit_sched_heat(42, 90, 4));
    CHECK(cfjit_sched_heat(42, 90, 1) == 1);
    CHECK(!cfjit_sched_stop(42, 90));
    CHECK(cfjit_sched_heat(42, 90, 1) == -1);
    submit(&cancel, 90, -1);
    await_state(90, -2);
    resume_compiler();
    finish(&cancel, 0);
    CHECK(count == 9 && order[8] == -5);
}

static void stop_notifications(void) {
    CHECK(cfjit_sched_start(42, 60, 1));
    CHECK(cfjit_sched_start(42, 61, 1));
    CHECK(cfjit_sched_start(43, 60, 1));
    unsigned before = broadcasts;
    CHECK(!cfjit_sched_stop(42, 60));
    CHECK(broadcasts == before + 1);
    CHECK(!cfjit_sched_stop(42, 60));
    CHECK(!cfjit_sched_stop(42, 62));
    CHECK(broadcasts == before + 1);
    CHECK(!cfjit_sched_stop(42, 0));
    CHECK(broadcasts == before + 2 && !lookup(43, 60)->stopped);
    CHECK(!cfjit_sched_cancel(42, 0));
    CHECK(broadcasts == before + 4); /* Only the two reclaimed slots. */
    CHECK(!cfjit_sched_cancel(43, 60));
    CHECK(broadcasts == before + 6); /* Direct cancel still stops and frees. */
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
    CHECK(!cfjit_sched_budget(42, 62, 2));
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
    CHECK(!cfjit_sched_budget(42, 70, 4));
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

#ifdef _WIN32
static void deferred_launch(void) {
    count = 0;
    block_at = -1;
    timer_mode = HELD_TIMER;
    CHECK(cfjit_sched_start(42, 80, 5));
    CHECK(!cfjit_sched_budget(42, 80, 4));
    CHECK(!cfjit_sched_wait(42, 80, 1));
    acquire();
    int supported = lookup(42, 80)->wake != NULL;
    release();
    if (supported) {
        CHECK(!cfjit_sched_wait(42, 80, 2));
        CHECK(!cfjit_sched_wait(42, 80, 2));
        CHECK(count == 2 && same_thread(threads[1], current_thread()));
        CHECK(!cfjit_sched_stop(42, 80));
        request a, b;
        submit(&a, 80, -1);
        submit(&b, 0, -1);
        finish(&a, 0);
        finish(&b, 0);
        CHECK(!lookup(42, 0) && count == 2);

        /* Expiry during a synchronous demand must not start a competing
         * compiler or lose the background work when the caller returns. */
        count = 0;
        block_at = 2;
        CHECK(cfjit_sched_start(42, 81, 4));
        CHECK(!cfjit_sched_budget(42, 81, 2));
        CHECK(!cfjit_sched_wait(42, 81, 1));
        submit(&a, 81, 2);
        await_state(81, -1);
        LARGE_INTEGER due;
        due.QuadPart = -1;
        acquire();
        generation *g = lookup(42, 81);
        CHECK(SetWaitableTimer(g->timer, &due, 0, NULL, NULL, FALSE));
        release();
        for (int i = 0; i < 5000; ++i) {
            acquire();
            int expired = g->elapsed;
            release();
            if (expired) break;
            pause_test();
        }
        acquire();
        CHECK(g->elapsed && g->state == CALLER && count == 2);
        release();
        resume_compiler();
        finish(&a, 0);
        await_state(81, -3);
        CHECK(!cfjit_sched_cancel(42, 81));
        CHECK(count == 4 && order[2] == 0 && order[3] == 3);

        /* Hot units bypass a pending timer without spawning a second
         * worker when the timer eventually fires. */
        count = 0;
        block_at = -10;
        CHECK(cfjit_sched_start(42, 82, 2));
        CHECK(!cfjit_sched_budget(42, 82, 1));
        CHECK(!cfjit_sched_wait(42, 82, 0));
        CHECK(cfjit_sched_heat(42, 82, 0) == 1);
        await_state(82, -3);
        CHECK(!cfjit_sched_cancel(42, 82));
        CHECK(count == 3 && order[1] == -1 && order[2] == 1);
    } else {
        CHECK(!cfjit_sched_cancel(42, 80));
    }
    timer_mode = FAILED_TIMER;
    demand(); /* Arming failure still starts a normal dedicated worker. */
    timer_mode = NORMAL_TIMER;
}
#endif

int main(void) {
    bounds();
    stop_notifications();
    first_demand();
    pack_budget();
    pack_demand();
    learned_prefetch();
    sparse_prefetch();
    periodic_prefetch();
    scale_and_budget();
    demand();
    hot_units();
    retirement();
    snapshot();
#ifdef _WIN32
    deferred_launch();
    DWORD before, after;
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &before));
#endif
    for (int i = 0; i < 16; ++i) {
        demand();
        hot_units();
        retirement();
#ifdef _WIN32
        deferred_launch();
#endif
    }
#ifdef _WIN32
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &after) && before == after);
#endif
    puts("PASS lazy dispatch: 100003 demands, sparse blocks, budgets, CPU, priority, heat, shutdown, fork pause");
    return 0;
}
