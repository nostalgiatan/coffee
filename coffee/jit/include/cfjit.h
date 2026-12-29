/* cfjit: the Coffee JIT as a library. Link libcfjit.a with -pthread; see jit/README.md.
 *
 * A context holds the functions the host offers and the modules loaded. A module is a .cflib file
 * linked in memory. Use coffee2 prog.cf --emit-lib=runtime for a target-specific module
 * or --emit-lib for a portable library. Its `c def` functions keep their names and the C calling
 * convention (System V on Linux x86-64, Microsoft x64 on Windows). The module calls the host's functions by the names given to
 * cfjit_register (declared in the module's source by a .cfc file, `c def log_line(msg: str) -> void:`,
 * and `from host import log_line of c`).
 *
 * The POSIX libraries and Win64 DLL allow concurrent calls across contexts and, for eligible
 * exports, within a context. The standalone cfjit.o has one API
 * coordinator and can start native threads inside cfjit_map_i64.
 * On Linux, *_isolated and submit/wait/cancel require a single-threaded parent.
 * Multithreaded Linux hosts can use the *_worker functions for process isolation.
 * Win64 also supports isolated calls and workers. Build modules for Windows.
 * Loading, binding, compilation and checked calls execute in the host.
 * Only explicit worker, isolated and async process requests can launch a
 * child. Batch and compiler workers are threads. This is not a sandbox
 * for guest code or callbacks. Check cfjit_caps() before requesting a
 * mode. Unsupported portable process entries return -8 without execution. */
#ifndef CFJIT_H
#define CFJIT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Context and module handles are opaque positive integers. This library
 * never recycles them during its lifetime in a process. A module handle
 * is valid only in the context which loaded that module. */
typedef int64_t cfjit_ctx;   /* 0 is no context */

/* Runtime capability flags returned by cfjit_caps(). */
enum {
    CFJIT_CAP_THREADED      = 1 << 0, /* concurrent checked calls across/within contexts */
    CFJIT_CAP_OWNER         = 1 << 1, /* cfjit_owner_new / replace / drain */
    CFJIT_CAP_SWAP          = 1 << 2, /* atomic cfjit_swap */
    CFJIT_CAP_WORKER        = 1 << 3, /* cfjit_run (CFJIT_WORKER) / cfjit_run_*_worker */
    CFJIT_CAP_SANDBOX       = 1 << 4, /* cfjit_run (CFJIT_SANDBOX) */
    CFJIT_CAP_FORK_ISOLATED = 1 << 5, /* cfjit_*_isolated */
    CFJIT_CAP_ASYNC_JOBS    = 1 << 6, /* cfjit_submit_* / wait / cancel / cancel_all */
    CFJIT_CAP_SOURCE        = 1 << 7, /* optional in-process source front end */
};

/* Returns a bitmask of CFJIT_CAP_* supported by this linked library. */
int64_t cfjit_caps(void);

/* At most 16 live contexts. Returns 0 on capacity or handle exhaustion. */
cfjit_ctx cfjit_new(void);
/* Threaded libraries (Linux pthread, macOS, Windows x64/ARM64). Creates a
 * managed context with the same capacity and handle rules. Use register/load,
 * checked calls and close as usual. unsafe_sym always returns NULL and
 * registrations reject all JIT addresses. Single-coordinator cfjit.o returns
 * 0 (unsupported). */
cfjit_ctx cfjit_owner_new(void);

/* Managed contexts only. Publish the replacement and reclaim n on the
 * last checked return, immediately if unpinned. Never waits for a caller.
 * Same handle, dependency, rollback and error rules as cfjit_replace,
 * except publication may overlap checked calls. An exclusive call keeps its
 * original transitive import graph until return, even across repeated edits.
 * Surviving importers then use the latest published bindings. Other calls
 * remain excluded during exclusive execution. Competing edits and unreaped
 * jobs return -6. Ordinary contexts return -1.
 * No module address may escape a call, even through an integer or callback. */
int64_t cfjit_owner_replace(cfjit_ctx, int64_t n, const void *data, int64_t len,
                            char *err, int64_t errn);

/* Nonblocking snapshot. 0 when all deferred generations have drained,
 * -6 during deferred publication or while retired pins remain, -1 for
 * invalid or ordinary contexts. Excludes live calls and mappings kept
 * explicitly by cfjit_replace. Never spin on this from a callback. */
int64_t cfjit_owner_drain(cfjit_ctx);

/* Snapshot one live managed generation into four caller-owned int64_t
 * slots. The slots count total groups, ready groups, completed hot upgrades
 * and failed materializations (including failed upgrades), in that order.
 * Eagerly compiled modules report four zeros. Returns 0 on success, or -1
 * for an invalid owner, generation or output pointer without writing out. */
int64_t cfjit_owner_progress(cfjit_ctx ctx, int64_t generation, int64_t *out);

/* Set the cumulative speculative work limit (0..1048576 units, default 0).
 * Returns 0 on success, -1 for invalid input or -6 on scheduler failure. */
int64_t cfjit_owner_budget(cfjit_ctx ctx, int64_t generation, int64_t units);

/* Write eight int64_t values for a managed generation. In order these are
 * logical functions, decoded functions, functions compiled to machine code,
 * mapped bytes, background CPU ns (-1 if unavailable), completed demand
 * units, completed hot upgrades and completed speculative units. Repeated
 * decoding and compilation count each execution. Returns 0 on success or
 * -1 on invalid input, leaving output unchanged. */
int64_t cfjit_owner_metrics(cfjit_ctx ctx, int64_t generation, int64_t *out);
/* Cache hits for this live managed generation. Zero means no hits.
 * Returns -1 for an invalid managed context or generation. */
int64_t cfjit_owner_cache_hits(cfjit_ctx ctx, int64_t generation);
/* Live RX pages including padding and retained tiers, or -1 on invalid generation. */
int64_t cfjit_owner_executable_bytes(cfjit_ctx ctx, int64_t generation);

/* Unmaps live and retired modules and drops their metadata. Stop all direct
 * uses of module addresses first. Returns 0 on success, -1 for an invalid
 * context or -6 if busy, including while any job remains unreaped. */
int64_t cfjit_close(cfjit_ctx ctx);
/* Like cfjit_close, but ignores invalid or busy contexts. */
void cfjit_free(cfjit_ctx);

/* Offers a host function to modules loaded later. Returns 0 on success,
 * -1 on invalid input or -6 if busy. Names are local to the context.
 * Addresses inside another context's JIT mappings are rejected.
 * The host must keep its functions alive. */
int64_t cfjit_register(cfjit_ctx, const char *name, void *fn);

/* Same contract as cfjit_register, with a host guarantee that fn is thread-safe
 * and reentrant. Only genuine host functions qualify. No JIT module addresses
 * are allowed, even from this context. */
int64_t cfjit_register_parallel(cfjit_ctx, const char *name, void *fn);

/* Loads the module in data[0..n). Its handle (> 0), or a negative code with the reason in err[0..errn):
 * -1 bad context or invalid .cflib, -2 code generation failed, -3 memory or handles exhausted, -4 unresolved import
 * (the reason names it), -6 busy context.
 * Managed contexts check the entire checksum and directory. Eligible
 * runtime v2 bodies are decoded and verified on demand before generation.
 * A checked call, bind or import can report body, codegen or mapping errors.
 * Use cfjit_owner_progress for background completion and failures.
 * Ordinary contexts finish native code generation before returning. */
int64_t cfjit_load(cfjit_ctx, const void *data, int64_t n, char *err, int64_t errn);

/* Optional trusted, self-contained Coffee unit (1..1048576 bytes, no NUL).
 * Check CFJIT_CAP_SOURCE before resolving this symbol dynamically. Serial
 * builds require a single coordinator for all contexts. No sandbox, timeout,
 * imports or filesystem search. Source bytes are borrowed during this call.
 * Use a separate error buffer or NULL and zero. Returns a module handle,
 * -101 on front-end failure, or a negative load status. */
int64_t cfjit_load_source(cfjit_ctx ctx, const void *source, int64_t len,
                          char *err, int64_t errn);

/* Optional indexed-runtime API. Resolve all three names dynamically when
 * supporting older libraries, and require CFJIT_CAP_OWNER. Prepare copies
 * the input, checks its header, checksum, target and directory, and returns
 * a positive process-local handle. As for cfjit_load, deferred bodies are
 * verified on demand. Returns -1 on invalid input, -8 for unsupported
 * modules or runtimes, -6 when all 64 prepared slots are occupied.
 * A prepared handle can instantiate independent managed owners concurrently.
 * Release it exactly once before unloading the library. Existing instances
 * and loads that acquired the handle before release remain valid. */
int64_t cfjit_prepare(const void *data, int64_t n, char *err, int64_t errn);
int64_t cfjit_load_prepared(cfjit_ctx ctx, int64_t prepared, char *err, int64_t errn);
int64_t cfjit_prepared_release(int64_t prepared);

/* Threaded managed owner. Load a closed scalar runtime entry and its
 * dependencies, folding its last i64 argument into a fresh optimized
 * module. The original arity is 1..8. The new entry takes argc - 1 i64
 * values. The entry name must be free. Reject unsupported inputs (-2).
 * Use a separate owner or unload before binding a different constant. */
int64_t cfjit_load_constant_i64(cfjit_ctx, const void *data, int64_t n, const char *name,
                                int64_t argc, int64_t value, char *err, int64_t errn);


/* Unsafe raw address of module code, data or a host registration, or NULL if missing.
 * Direct use is untracked. The caller must check the ABI and keep the address valid
 * throughout use, including preventing concurrent swap, unload or context close/free.
 * Always returns NULL for a managed context. */
void *cfjit_unsafe_sym(cfjit_ctx, const char *name);

/* Calls by name. Vector forms borrow argc (0..8) consecutive int64_t values.
 * args may be NULL only for zero arguments. The module entry must match every
 * argument and the requested return (int64_t or void). Integer results require
 * out at call or wait time. Only success writes out. */

/* Trusted plugins only. Call a loaded entry in the host process. A plugin that
 * exits or faults can terminate the host. Returns 0 on normal return,
 * -1 invalid input, -2 signature or name mismatch, -6 busy. Optional err
 * is NUL-terminated on failure and cleared on success if errn is positive.
 *
 * cfjit_call_i64v and cfjit_call_void automatically allow concurrent calls on
 * one context when conservative analysis proves the exports stateless. Direct
 * calls to hosts registered with cfjit_register_parallel are eligible. Calls
 * through ordinary registrations and plugins that write shared state remain
 * exclusive. Managed contexts also check stateless module imports
 * transitively, allowing pure exports and reentrant host calls. A back
 * edge to an image under inspection falls back to exclusive execution.
 * Shared calls keep their original providers until return. If publication
 * changes a slot in use, new calls needing it get -6 until its last reader
 * returns. Conflicting calls or context updates return -6 (unload returns -2). */
int64_t cfjit_call_i64v(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                        int64_t *out, char *err, int64_t errn);
int64_t cfjit_call_void(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                        char *err, int64_t errn);

/* Trusted native call with 0..4 double arguments and a double result.
 * Requires CFJIT_CAP_THREADED. The standalone cfjit.o returns -8.
 * No implicit conversions. Mixed signatures and f32 entries return -2.
 * Uses the same generation reservations and busy policy as checked integer
 * calls. The caller owns all buffers. On failure *out is unchanged. */
int64_t cfjit_call_f64v(cfjit_ctx ctx, const char *name, const double *args, int64_t argc,
                        double *out, char *err, int64_t errn);

/* Caller-owned, copyable binding for trusted integer entries. Bind once for
 * 0..8 integer arguments. The value contains no pointers and needs no release.
 * Keep it unchanged within this library instance. It neither retains the
 * context nor pins a generation between calls. Each call checks the signature
 * and pins the live generation under the same rules as cfjit_call_i64v.
 * Replacement or unload invalidates the old binding (-2) even if the name
 * is reused. Bind again to select a new generation. Closing the context
 * returns subsequent calls to the invalid-context path (-1). Output values
 * are written only on success. Keep diagnostic storage separate. */
typedef struct { int64_t opaque[5]; } cfjit_bound_i64;
int64_t cfjit_bind_i64(cfjit_ctx, const char *name, int64_t argc, cfjit_bound_i64 *out,
                       char *err, int64_t errn);
int64_t cfjit_call_bound_i64v(cfjit_ctx, const cfjit_bound_i64 *entry,
                              const int64_t *args, int64_t argc, int64_t *out,
                              char *err, int64_t errn);

/* Trusted pure i64(i64) only. Apply to n > 0 elements with 1..16 threads
 * including the calling thread. Arrays may overlap. Failure leaves outputs
 * untouched. Returns -2 for unsupported entries (including host callbacks),
 * -1 for invalid arguments, -6 when busy or thread creation fails. */
int64_t cfjit_map_i64(cfjit_ctx, const char *name, const int64_t *inputs, int64_t n,
                       int64_t *outputs, int64_t workers, char *err, int64_t errn);
/* Same contract, with one generation reservation for the entire batch. */
int64_t cfjit_map_bound_i64(cfjit_ctx, const cfjit_bound_i64 *entry,
                            const int64_t *inputs, int64_t n, int64_t *outputs,
                            int64_t workers, char *err, int64_t errn);

/* Synchronous version-pinned calls in a threaded runtime. A generation of
 * zero selects the current definition. Otherwise the export must belong to
 * that live module. signature selects homogeneous i64 (0..8 arguments) or f64
 * (0..4). The callback must return normally on this thread. No longjmp or
 * unwinding across the ABI. The reservation lasts until callback return,
 * including across owner replacement. Nothing retains the token afterward.
 * As for every trusted call the host must validate the guest and inputs. */
/* High byte is the scalar kind, low byte is the number of arguments. */
static inline int64_t cfjit_scope_i64(int64_t n) { return n >= 0 && n <= 8 ? 256 + n : -1; }
static inline int64_t cfjit_scope_f64(int64_t n) { return n >= 0 && n <= 4 ? 512 + n : -1; }
typedef int64_t cfjit_scope;
typedef void (*cfjit_scope_fn)(cfjit_scope token, void *user);
int64_t cfjit_with_scope(cfjit_ctx, int64_t generation, const char *name,
                         int64_t signature, cfjit_scope_fn callback,
                         void *user, char *err, int64_t errn);
/* Only the innermost callback on the current thread may use its token.
 * Revocation prevents subsequent calls and does not release a pin early.
 * Status codes are 0 on success, -1 invalid arguments, -2 expired token
 * or wrong signature, -6 reentrant use and -8 standalone runtime.
 * Batches use rows > 0 and row-major, disjoint input/output arrays.
 * args may be NULL with zero arguments. Failure leaves output unchanged. */
int64_t cfjit_scope_revoke(cfjit_scope);
int64_t cfjit_scope_i64v(cfjit_scope, const int64_t *args, int64_t argc, int64_t *out);
int64_t cfjit_scope_f64v(cfjit_scope, const double *args, int64_t argc, double *out);

/* Optional fixed-prototype exports for short scalar calls. Pass host values
 * directly, with the same token checks and status codes as the v forms.
 * Requires a runtime exporting these symbols. Existing helpers below
 * continue to link against earlier scope runtimes. */
int64_t cfjit_direct_i64_0(cfjit_scope token, int64_t *out);
int64_t cfjit_direct_i64_1(cfjit_scope token, int64_t a, int64_t *out);
int64_t cfjit_direct_i64_2(cfjit_scope token, int64_t a, int64_t b, int64_t *out);
int64_t cfjit_direct_f64_0(cfjit_scope token, double *out);
int64_t cfjit_direct_f64_1(cfjit_scope token, double a, double *out);
int64_t cfjit_direct_f64_2(cfjit_scope token, double a, double b, double *out);

/* Typed scalar convenience calls. No additional library symbols, no
 * exposed code pointers. They use the same scope checks as the v forms. */
static inline int64_t cfjit_scope_i64_0(cfjit_scope token, int64_t *out) {
    return cfjit_scope_i64v(token, NULL, 0, out);
}
static inline int64_t cfjit_scope_i64_1(cfjit_scope token, int64_t a, int64_t *out) {
    const int64_t args[] = {a};
    return cfjit_scope_i64v(token, args, 1, out);
}
static inline int64_t cfjit_scope_i64_2(cfjit_scope token, int64_t a, int64_t b, int64_t *out) {
    const int64_t args[] = {a, b};
    return cfjit_scope_i64v(token, args, 2, out);
}
static inline int64_t cfjit_scope_i64_3(cfjit_scope token,
    int64_t a, int64_t b, int64_t c, int64_t *out) {
    const int64_t args[] = {a, b, c};
    return cfjit_scope_i64v(token, args, 3, out);
}
static inline int64_t cfjit_scope_i64_4(cfjit_scope token,
    int64_t a, int64_t b, int64_t c, int64_t d, int64_t *out) {
    const int64_t args[] = {a, b, c, d};
    return cfjit_scope_i64v(token, args, 4, out);
}
static inline int64_t cfjit_scope_i64_5(cfjit_scope token,
    int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t *out) {
    const int64_t args[] = {a, b, c, d, e};
    return cfjit_scope_i64v(token, args, 5, out);
}
static inline int64_t cfjit_scope_i64_6(cfjit_scope token,
    int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t *out) {
    const int64_t args[] = {a, b, c, d, e, f};
    return cfjit_scope_i64v(token, args, 6, out);
}
static inline int64_t cfjit_scope_i64_7(cfjit_scope token,
    int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t g, int64_t *out) {
    const int64_t args[] = {a, b, c, d, e, f, g};
    return cfjit_scope_i64v(token, args, 7, out);
}
static inline int64_t cfjit_scope_i64_8(cfjit_scope token,
    int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t g, int64_t h, int64_t *out) {
    const int64_t args[] = {a, b, c, d, e, f, g, h};
    return cfjit_scope_i64v(token, args, 8, out);
}
static inline int64_t cfjit_scope_f64_0(cfjit_scope token, double *out) {
    return cfjit_scope_f64v(token, NULL, 0, out);
}
static inline int64_t cfjit_scope_f64_1(cfjit_scope token, double a, double *out) {
    const double args[] = {a};
    return cfjit_scope_f64v(token, args, 1, out);
}
static inline int64_t cfjit_scope_f64_2(cfjit_scope token, double a, double b, double *out) {
    const double args[] = {a, b};
    return cfjit_scope_f64v(token, args, 2, out);
}
static inline int64_t cfjit_scope_f64_3(cfjit_scope token, double a, double b, double c, double *out) {
    const double args[] = {a, b, c};
    return cfjit_scope_f64v(token, args, 3, out);
}
static inline int64_t cfjit_scope_f64_4(cfjit_scope token,
    double a, double b, double c, double d, double *out) {
    const double args[] = {a, b, c, d};
    return cfjit_scope_f64v(token, args, 4, out);
}

/* Small callable values borrow the innermost live scope. Copying a value
 * copies only its token. Each call checks signature, thread and revocation
 * before entering the guest. C++ also accepts fn(a, b, &out).
 * The C functions remain header-only and work with older scope runtimes. */
#ifdef __cplusplus
#define CFJIT_APPLY(params, invoke) int64_t operator() params const { return invoke; }
#else
#define CFJIT_APPLY(params, invoke)
#endif
#define CFJIT_CALLABLE(name, params, invoke) \
    typedef struct name { \
        cfjit_scope token; \
        CFJIT_APPLY(params, invoke) \
    } name; \
    static inline name name##_from_scope(cfjit_scope token) { \
        name fn = {token}; \
        return fn; \
    }
#define CFJIT_SCALAR_CALLABLES(kind, T) \
    CFJIT_CALLABLE(cfjit_##kind##_nullary, (T *out), cfjit_scope_##kind##_0(token, out)) \
    CFJIT_CALLABLE(cfjit_##kind##_unary, (T a, T *out), cfjit_scope_##kind##_1(token, a, out)) \
    CFJIT_CALLABLE(cfjit_##kind##_binary, (T a, T b, T *out), cfjit_scope_##kind##_2(token, a, b, out)) \
    static inline int64_t cfjit_##kind##_nullary_call(cfjit_##kind##_nullary fn, T *out) { \
        return cfjit_scope_##kind##_0(fn.token, out); \
    } \
    static inline int64_t cfjit_##kind##_unary_call(cfjit_##kind##_unary fn, T a, T *out) { \
        return cfjit_scope_##kind##_1(fn.token, a, out); \
    } \
    static inline int64_t cfjit_##kind##_binary_call(cfjit_##kind##_binary fn, T a, T b, T *out) { \
        return cfjit_scope_##kind##_2(fn.token, a, b, out); \
    }
CFJIT_SCALAR_CALLABLES(i64, int64_t)
CFJIT_SCALAR_CALLABLES(f64, double)
#undef CFJIT_SCALAR_CALLABLES
#undef CFJIT_CALLABLE
#undef CFJIT_APPLY

int64_t cfjit_scope_batch_i64(cfjit_scope, const int64_t *args, int64_t argc,
                              int64_t rows, int64_t *out);
int64_t cfjit_scope_batch_f64(cfjit_scope, const double *args, int64_t argc,
                              int64_t rows, double *out);

/* Synchronous child process. The two unary forms take int64_t(int64_t). All forms return 0 on
 * normal return. Optional err[0..errn) gets a NUL-terminated diagnostic on failure or an empty
 * string on success. -1 invalid argument/context, -2 no matching module entry, -3 module load failed,
 * -4 child exited without returning (even exit(0)), -5 fatal signal, -6 busy or isolation failed.
 * Private memory changes are lost. Inherited descriptors and shared mappings can have side effects.
 * No timeout or security sandbox. See README.md for the fork and SIGCHLD requirements. */
int64_t cfjit_call_i64_isolated(cfjit_ctx, const char *name, int64_t arg, int64_t *out,
                                char *err, int64_t errn);

/* Also isolates loading the .cflib. The entry must be a new export of this module. Nothing is
 * installed in the parent context. */
int64_t cfjit_run_i64_isolated(cfjit_ctx, const void *data, int64_t n, const char *name,
                               int64_t arg, int64_t *out, char *err, int64_t errn);

/* As above, call uses a loaded entry and run loads the supplied module in the child. */
int64_t cfjit_call_i64v_isolated(cfjit_ctx, const char *name, const int64_t *args, int64_t argc,
                                 int64_t *out, char *err, int64_t errn);
int64_t cfjit_run_i64v_isolated(cfjit_ctx, const void *data, int64_t n, const char *name,
                                const int64_t *args, int64_t argc, int64_t *out, char *err, int64_t errn);
int64_t cfjit_call_void_isolated(cfjit_ctx, const char *name, const int64_t *args, int64_t argc,
                                 char *err, int64_t errn);
int64_t cfjit_run_void_isolated(cfjit_ctx, const void *data, int64_t n, const char *name,
                                const int64_t *args, int64_t argc, char *err, int64_t errn);

/* Asynchronous calls on loaded entries. On Windows x64, submit starts a
 * thread. Name and signature checks and the snapshot occur when that thread
 * makes the isolated call. Errors may therefore surface at wait.
 * On Linux each submit forks a snapshot under
 * the same fork and SIGCHLD requirements as *_isolated. It returns immediately
 * with a positive job handle, -1 for invalid input, -2 for a name or signature
 * mismatch, or -6 for a busy context, full job table or system failure.
 * Up to 16 jobs per context may await reaping. Earlier jobs do not block
 * further submissions, cfjit_replace or unload. Each child keeps its snapshot.
 * Until all jobs are reaped, cfjit_close returns -6 and cfjit_free does nothing. */
int64_t cfjit_submit_i64v(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                          char *err, int64_t errn);
int64_t cfjit_submit_void(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                          char *err, int64_t errn);

/* Wait and reap. The timeout starts at wait, with 0 for unlimited or
 * 1..2147483647 milliseconds. On Linux timeout kills and reaps the child
 * and returns -7. On Windows x64 timeout notifies the supervisor to stop
 * its private worker process tree, then joins it before returning -7.
 * This is not a hard deadline. In particular, a host callback already
 * running on the supervisor must return before cancellation can finish.
 * Do not wait for or cancel a job from its own callback. No host thread
 * is forcibly terminated. A job being reaped still blocks close and swap.
 * Otherwise child results use the *_isolated statuses. Pass NULL for a void job
 * and a writable int64_t pointer for an i64 job. Failure leaves out unchanged.
 * Invalid wait arguments return -1 without consuming the job. A failure
 * reading the initial clock returns -6 and also leaves the job pending. Both wait and
 * cancel return -1 for invalid, stale, already reaped or other-context jobs. */
int64_t cfjit_wait(cfjit_ctx ctx, int64_t job, int64_t *out, int64_t timeout_ms,
                   char *err, int64_t errn);
/* Linux terminates and reaps the job. Windows x64 signals the supervisor
 * and joins it with the same callback constraints. Returns 0 on success. */
int64_t cfjit_cancel(cfjit_ctx ctx, int64_t job);
/* Windows x64 requests cancellation and joins each job thread as above.
 * In a single-threaded Linux parent, cancel and reap all jobs in this
 * context, discarding results. Returns 0 even if already empty, -1 for an
 * invalid context, -6 if busy (no change) or cancellation failed (some
 * jobs may have been reaped). Does not close the context or unload code. */
int64_t cfjit_cancel_all(cfjit_ctx ctx);

/* One named call in a fresh worker process (Linux POSIX libraries and Windows
 * x86-64 DLL). Supply the matching cfjit/cfjit.exe executable. NULL out
 * requests a void entry. CFJIT_WORKER runs native code and requires
 * heap_mb == 0. CFJIT_SANDBOX rejects imports. Linux verifies machine code and
 * disables standard streams. Windows uses a Job Object. Unsupported sandbox
 * requests return -8. On Linux heap_mb limits the sandbox allocator in MiB
 * (0 = default, 1..4096 capped at the image limit), not process RSS.
 * On Windows a positive limit caps process memory through the Job Object. Status codes match
 * the workers below, plus -8 for sandbox rejection. No request falls back to
 * a less restrictive execution mode. */
enum { CFJIT_WORKER = 0, CFJIT_SANDBOX = 1 };
int64_t cfjit_run(const char *exe, const void *data, int64_t n, const char *name,
                  const int64_t *args, int64_t argc, int64_t *out, int64_t mode,
                  int64_t timeout_ms, int64_t heap_mb, char *err, int64_t errn);

/* Multithreaded hosts may call these concurrently (Linux POSIX libraries and
 * Windows x86-64 DLL). Pass the explicit path to a native cfjit/cfjit.exe
 * executable in exe. Each call starts a fresh process that loads the supplied
 * .cflib without inheriting any context, modules or host registrations.
 * timeout_ms accepts 0 (unlimited) or 1..2147483647. Status codes: 0 success,
 * -1 invalid input, -2 entry mismatch, -3 load failure, -4 early exit,
 * -5 crash/fatal signal, -6 launch/supervision failure, -7 timeout.
 * On POSIX keep SIGCHLD waitable. No permission sandbox. */
int64_t cfjit_run_i64v_worker(const char *exe, const void *data, int64_t n, const char *name,
                              const int64_t *args, int64_t argc, int64_t *out, int64_t timeout_ms,
                              char *err, int64_t errn);
int64_t cfjit_run_void_worker(const char *exe, const void *data, int64_t n, const char *name,
                              const int64_t *args, int64_t argc, int64_t timeout_ms,
                              char *err, int64_t errn);

/* Unmap module n and drop its metadata. 0 on success, -1 invalid context
 * or module, -2 the context is busy or another live or retired module
 * still imports it. */
int64_t cfjit_unload(cfjit_ctx, int64_t n);

/* Replaces module `n` by the .cflib in data[0..len): the new one is linked first, then the other modules'
 * calls into the old one are rebound to the functions of the same names in the new one. The old module
 * stays mapped; free it with cfjit_unload when nothing runs there. The handle of the new module, or a
 * negative code. In addition to load failures, -1 covers a stale or retired module, -5 a missing
 * dependency (bindings unchanged), -6 a busy context. Imported names must keep their ABI. */
int64_t cfjit_replace(cfjit_ctx, int64_t n, const void *data, int64_t len, char *err, int64_t errn);

/* Like cfjit_replace, but atomically rebinds all importers (including retired
 * ones) and unmaps n before returning the new handle. Stop all direct uses of
 * raw addresses in the affected modules first. Imported names must keep their
 * ABI. Returns -6 while any call, edit or unreaped job occupies this context.
 * On any failure the old module and its bindings remain unchanged. */
int64_t cfjit_swap(cfjit_ctx, int64_t n, const void *data, int64_t len, char *err, int64_t errn);

#ifdef __cplusplus
}
#endif
#endif
