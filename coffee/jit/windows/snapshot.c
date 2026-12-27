/* Coffee-level state snapshot isolation for Windows (cfjit_call_*_isolated).
 * Records each loaded module's .cflib bytes and writable [data_at, slot_at)
 * region, copies live mutated globals into a fresh cfjit.exe --worker child,
 * and bridges up to 32 host C callbacks (up to 8 int64_t args each) via RPC. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../include/cfjit.h"

extern int cfjit_win_find_worker_exe(char *out_utf8, int cap);
extern int64_t cfjit_win_invoke_worker_rpc(const char *exe, const void *data, int64_t n,
                                           const char *name, const int64_t *args, int64_t argc,
                                           int64_t *out, int is_void, int64_t mode,
                                           int64_t timeout_ms, int64_t heap_mb,
                                           const void *snap, int64_t snap_n,
                                           const char *const *cb_names, const uintptr_t *cb_fns,
                                           int64_t cb_count, char *err, int64_t errn);

static SRWLOCK snap_lock = SRWLOCK_INIT;
typedef struct HostFnEntry {
    int64_t ctx;
    char *name;
    uintptr_t fn;
    struct HostFnEntry *next;
} HostFnEntry;

static HostFnEntry *host_head = NULL;

void cfjit_win_snapshot_register(int64_t ctx, const char *name, void *fn_addr) {
    if (ctx <= 0 || !name || !*name || !fn_addr)
        return;
    size_t len = strlen(name) + 1;
    HostFnEntry *e = (HostFnEntry *)calloc(1, sizeof(*e));
    if (!e)
        return;
    e->name = (char *)malloc(len);
    if (!e->name) {
        free(e);
        return;
    }
    memcpy(e->name, name, len);
    e->ctx = ctx;
    e->fn = (uintptr_t)fn_addr;
    AcquireSRWLockExclusive(&snap_lock);
    e->next = host_head;
    host_head = e;
    ReleaseSRWLockExclusive(&snap_lock);
}

typedef struct SnapEntry {
    int64_t ctx;
    int64_t mod_h;
    int64_t cflib_n;
    uintptr_t base;
    int64_t data_at;
    int64_t rw_size;
    struct SnapEntry *next;
    unsigned char cflib[];
} SnapEntry;

static SnapEntry *snap_head = NULL;

static void set_err(char *err, int64_t errn, const char *msg) {
    if (!err || errn <= 0)
        return;
    size_t cap = (size_t)errn;
    size_t len = strlen(msg);
    if (len >= cap)
        len = cap - 1;
    memcpy(err, msg, len);
    err[len] = '\0';
}

void cfjit_win_snapshot_record(int64_t ctx, int64_t mod_h, const void *data,
                               int64_t len, int64_t base, int64_t data_at,
                               int64_t rw_size) {
    if (ctx <= 0 || mod_h <= 0 || !data || len <= 0 || rw_size < 0)
        return;
    /* The image and its list node have exactly the same lifetime. */
    if ((uint64_t)len > SIZE_MAX - sizeof(SnapEntry))
        return;
    SnapEntry *e = (SnapEntry *)malloc(sizeof(*e) + (size_t)len);
    if (!e)
        return;
    memcpy(e->cflib, data, (size_t)len);
    e->ctx = ctx;
    e->mod_h = mod_h;
    e->cflib_n = len;
    e->base = (uintptr_t)base;
    e->data_at = data_at;
    e->rw_size = rw_size;

    AcquireSRWLockExclusive(&snap_lock);
    e->next = snap_head;
    snap_head = e;
    ReleaseSRWLockExclusive(&snap_lock);
}

void cfjit_win_snapshot_drop(int64_t ctx, int64_t mod_h) {
    if (ctx <= 0 || mod_h < 0)
        return;
    HostFnEntry *hosts = NULL;
    SnapEntry *images = NULL;
    AcquireSRWLockExclusive(&snap_lock);
    if (mod_h == 0) {
        /* Context close. Readers copy names under this same lock before RPC. */
        HostFnEntry **link = &host_head;
        while (*link) {
            HostFnEntry *entry = *link;
            if (entry->ctx == ctx) {
                *link = entry->next;
                entry->next = hosts;
                hosts = entry;
            } else {
                link = &entry->next;
            }
        }
    }
    SnapEntry **pp = &snap_head;
    while (*pp) {
        if ((*pp)->ctx == ctx && (!mod_h || (*pp)->mod_h == mod_h)) {
            SnapEntry *e = *pp;
            *pp = e->next;
            e->next = images;
            images = e;
            if (mod_h)
                break;
        } else {
            pp = &(*pp)->next;
        }
    }
    ReleaseSRWLockExclusive(&snap_lock);
    /* No list entry escapes the shared reader lock. Free detached storage
     * without blocking unrelated snapshot readers on the allocator. */
    while (images) {
        SnapEntry *next = images->next;
        free(images);
        images = next;
    }
    while (hosts) {
        HostFnEntry *next = hosts->next;
        free(hosts->name);
        free(hosts);
        hosts = next;
    }
}

static int64_t call_isolated_snapshot(cfjit_ctx ctx, const char *name,
                                      const int64_t *args, int64_t argc,
                                      int64_t *out, int is_void,
                                      char *err, int64_t errn) {
    if (ctx <= 0 || !name || !*name || (!is_void && !out) ||
        argc < 0 || argc > 8 || (argc > 0 && !args)) {
        set_err(err, errn, "invalid isolated call argument");
        return -1;
    }
    char exe[4096];
    if (cfjit_win_find_worker_exe(exe, sizeof(exe)) != 0) {
        set_err(err, errn, "cannot locate cfjit.exe beside cfjit.dll");
        return -6;
    }

    int64_t last_rc = -2;
    char last_err[256] = "no matching module entry";

    /* Snapshot matching candidates under the shared lock, then invoke outside it. */
    typedef struct {
        unsigned char *cflib;
        int64_t cflib_n;
        unsigned char *state;
        int64_t rw_size;
    } Copy;

    size_t count = 0, cap = 0;
    Copy *copies = NULL;
    char *cb_names[32] = {0};
    uintptr_t cb_fns[32] = {0};
    int64_t cb_count = 0;

    AcquireSRWLockShared(&snap_lock);
    for (HostFnEntry *h = host_head; h && cb_count < 32; h = h->next) {
        if (h->ctx != ctx)
            continue;
        size_t len = strlen(h->name) + 1;
        char *dup = (char *)malloc(len);
        if (!dup)
            break;
        memcpy(dup, h->name, len);
        cb_names[cb_count] = dup;
        cb_fns[cb_count] = h->fn;
        ++cb_count;
    }
    for (SnapEntry *e = snap_head; e; e = e->next) {
        if (e->ctx != ctx)
            continue;
        if (count == cap) {
            size_t ncap = cap ? cap * 2 : 4;
            Copy *nc = (Copy *)realloc(copies, ncap * sizeof(*nc));
            if (!nc)
                break;
            copies = nc;
            cap = ncap;
        }
        unsigned char *cbuf = (unsigned char *)malloc((size_t)e->cflib_n);
        unsigned char *sbuf = e->rw_size > 0 ? (unsigned char *)malloc((size_t)e->rw_size) : NULL;
        if (!cbuf || (e->rw_size > 0 && !sbuf)) {
            free(cbuf);
            free(sbuf);
            break;
        }
        memcpy(cbuf, e->cflib, (size_t)e->cflib_n);
        if (e->rw_size > 0)
            memcpy(sbuf, (const void *)(e->base + (uintptr_t)e->data_at), (size_t)e->rw_size);
        copies[count].cflib = cbuf;
        copies[count].cflib_n = e->cflib_n;
        copies[count].state = sbuf;
        copies[count].rw_size = e->rw_size;
        ++count;
    }
    ReleaseSRWLockShared(&snap_lock);

    for (size_t i = 0; i < count; ++i) {
        int64_t rc = cfjit_win_invoke_worker_rpc(exe, copies[i].cflib, copies[i].cflib_n,
                                                 name, args, argc, out, is_void,
                                                 CFJIT_WORKER, 0, 0,
                                                 copies[i].state, copies[i].rw_size,
                                                 (const char *const *)cb_names, cb_fns, cb_count,
                                                 last_err, sizeof(last_err));
        last_rc = rc;
        if (rc != -2)
            break;
    }

    for (int64_t i = 0; i < cb_count; ++i)
        free(cb_names[i]);
    for (size_t i = 0; i < count; ++i) {
        free(copies[i].cflib);
        free(copies[i].state);
    }
    free(copies);

    if (last_rc != 0)
        set_err(err, errn, last_err);
    else if (err && errn > 0)
        err[0] = '\0';
    return last_rc;
}

int64_t cfjit_call_i64_isolated(cfjit_ctx ctx, const char *name, int64_t arg,
                                int64_t *out, char *err, int64_t errn) {
    return call_isolated_snapshot(ctx, name, &arg, 1, out, 0, err, errn);
}

int64_t cfjit_call_i64v_isolated(cfjit_ctx ctx, const char *name,
                                 const int64_t *args, int64_t argc,
                                 int64_t *out, char *err, int64_t errn) {
    return call_isolated_snapshot(ctx, name, args, argc, out, 0, err, errn);
}

int64_t cfjit_call_void_isolated(cfjit_ctx ctx, const char *name,
                                 const int64_t *args, int64_t argc,
                                 char *err, int64_t errn) {
    return call_isolated_snapshot(ctx, name, args, argc, NULL, 1, err, errn);
}
