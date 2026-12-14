/* cfjit: the Coffee JIT as a library. Link libcfjit.a with -pthread; see jit/README.md.
 *
 * A context holds the functions the host offers and the modules loaded. A module is a .cir file
 * (coffee2 prog.cf --emit-cir) linked in memory. Its `c def` functions keep their names and the C calling
 * convention (System V on x86-64). The module calls the host's functions by the names given to
 * cfjit_register (declared in the module's source by a .cfc file, `c def log_line(msg: str) -> void:`,
 * and `from host import log_line of c`).
 *
 * Different contexts can execute concurrently. Only one execution at a time per context:
 * another call or run on a busy context returns -6. The *_isolated functions still require
 * a single-threaded Linux process. Multithreaded hosts can launch cfjit --worker as a
 * separate executable (see README.md). */
#ifndef CFJIT_H
#define CFJIT_H
#include <stddef.h>
#include <stdint.h>

/* Context and module handles are opaque positive integers. This library
 * never recycles them during its lifetime in a process. A module handle
 * is valid only in the context which loaded that module. */
typedef int64_t cfjit_ctx;   /* 0 is no context */

/* At most 16 live contexts. Returns 0 on capacity or handle exhaustion. */
cfjit_ctx cfjit_new(void);
/* Unmaps live and retired modules and drops their metadata. Stop all direct
 * uses of module addresses first. Returns 0 on success, -1 for an invalid
 * context or -6 if busy. */
int64_t cfjit_close(cfjit_ctx ctx);
/* Like cfjit_close, but ignores invalid or busy contexts. */
void cfjit_free(cfjit_ctx);

/* Offers a host function to modules loaded later. Returns 0 on success,
 * -1 on invalid input or -6 if busy. Names are local to the context.
 * Addresses inside another context's JIT mappings are rejected.
 * The host must keep its functions alive. */
int64_t cfjit_register(cfjit_ctx, const char *name, void *fn);

/* Loads the module in data[0..n). Its handle (> 0), or a negative code with the reason in err[0..errn):
 * -1 bad context or CIR, -2 code generation failed, -3 memory or handles exhausted, -4 unresolved import
 * (the reason names it), -6 busy context. */
int64_t cfjit_load(cfjit_ctx, const void *data, int64_t n, char *err, int64_t errn);

/* Unsafe raw address of module code, data or a host registration, or NULL if missing.
 * Direct use is untracked. The caller must check the ABI and keep the address valid
 * throughout use, including preventing concurrent unload or context close/free. */
void *cfjit_unsafe_sym(cfjit_ctx, const char *name);

/* Synchronous calls by name. Vector forms borrow argc (0..8) consecutive int64_t
 * values. args may be NULL only for zero arguments. The module entry must match
 * every argument and the requested return (int64_t or void). Integer forms require
 * out and write it only on success. */

/* Trusted plugins only. Call a loaded entry in the host process. A plugin that
 * exits or faults can terminate the host. Returns 0 on normal return,
 * -1 invalid input, -2 signature or name mismatch, -6 busy. Optional err
 * is NUL-terminated on failure and cleared on success if errn is positive. */
int64_t cfjit_call_i64v(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                        int64_t *out, char *err, int64_t errn);
int64_t cfjit_call_void(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                        char *err, int64_t errn);

/* Synchronous child process. The two unary forms take int64_t(int64_t). All forms return 0 on
 * normal return. Optional err[0..errn) gets a NUL-terminated diagnostic on failure or an empty
 * string on success. -1 invalid argument/context, -2 no matching module entry, -3 module load failed,
 * -4 child exited without returning (even exit(0)), -5 fatal signal, -6 busy or isolation failed.
 * Private memory changes are lost. Inherited descriptors and shared mappings can have side effects.
 * No timeout or security sandbox. See README.md for the fork and SIGCHLD requirements. */
int64_t cfjit_call_i64_isolated(cfjit_ctx, const char *name, int64_t arg, int64_t *out,
                                char *err, int64_t errn);

/* Also isolates loading the .cir. The entry must be a new export of this module. Nothing is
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

/* Unmap module n and drop its metadata. 0 on success, -1 invalid context
 * or module, -2 the context is busy or another live or retired module
 * still imports it. */
int64_t cfjit_unload(cfjit_ctx, int64_t n);

/* Replaces module `n` by the .cir in data[0..len): the new one is linked first, then the other modules'
 * calls into the old one are rebound to the functions of the same names in the new one. The old module
 * stays mapped; free it with cfjit_unload when nothing runs there. The handle of the new module, or a
 * negative code. In addition to load failures, -1 covers a stale or retired module, -5 a missing
 * dependency (bindings unchanged), -6 a busy context. Imported names must keep their ABI. */
int64_t cfjit_replace(cfjit_ctx, int64_t n, const void *data, int64_t len, char *err, int64_t errn);

#endif
