/* cfjit: the Coffee JIT as a library. Link libcfjit.a (and libc); see jit/README.md.
 *
 * A context holds the functions the host offers and the modules loaded. A module is a .cir file
 * (coffee2 prog.cf --emit-cir) linked in memory. Its `c def` functions keep their names and the C calling
 * convention (System V on x86-64). Prefer isolated calls by name. The module calls the
 * host's functions by the names given to cfjit_register (declared in the module's source by a .cfc file,
 * `c def log_line(msg: str) -> void:`, and `from host import log_line of c`).
 *
 * No function may be called from two threads at once for one process (the compiler's switches are
 * global). A direct call through cfjit_unsafe_sym runs on the caller's thread and stack and can exit the
 * host. The isolated calls below require a single-threaded Linux process.
 * Multithreaded hosts can launch cfjit --worker as a separate executable (see README.md). */
#ifndef CFJIT_H
#define CFJIT_H
#include <stddef.h>

/* Treat both context and module handles as opaque positive longs. This
 * library never recycles them during its lifetime in a process. A module
 * handle is valid only in the context which loaded that module. */
typedef long cfjit_ctx;   /* 0 is no context */

/* At most 16 live contexts. Returns 0 on capacity or handle exhaustion. */
cfjit_ctx cfjit_new(void);
/* Unmaps live and retired modules and drops their metadata. Stop all direct
 * calls first. Stale handles and a close from the context's own isolated
 * callback have no effect. */
void cfjit_free(cfjit_ctx);

/* Offers a host function to modules loaded later. Returns 0 or -1. Names
 * are local to the context. Addresses inside another context's JIT mappings
 * are rejected. The host must keep its functions alive. */
long cfjit_register(cfjit_ctx, const char *name, void *fn);

/* Loads the module in data[0..n). Its handle (> 0), or a negative code with the reason in err[0..errn):
 * -1 bad context or CIR, -2 code generation failed, -3 memory or handles exhausted, -4 unresolved import (the
 * reason names it). */
long cfjit_load(cfjit_ctx, const void *data, long n, char *err, long errn);

/* Unsafe raw address of module code, data or a host registration, or NULL if missing.
 * No signature check or isolation. Module addresses expire on unload or context free. */
void *cfjit_unsafe_sym(cfjit_ctx, const char *name);

/* Synchronous child process. The two unary forms take long(long). All forms return 0 on
 * normal return. Integer forms require out and write it only on success. Optional err[0..errn)
 * gets a NUL-terminated diagnostic on failure or an empty string on success.
 * -1 invalid argument/context, -2 no matching module entry, -3 module load failed,
 * -4 child exited without returning (even exit(0)), -5 fatal signal, -6 isolation failed.
 * Private memory changes are lost. Inherited descriptors and shared mappings can have side effects.
 * No timeout or security sandbox. See README.md for the fork and SIGCHLD requirements. */
long cfjit_call_i64_isolated(cfjit_ctx, const char *name, long arg, long *out, char *err, long errn);

/* Also isolates loading the .cir. The entry must be a new export of this module. Nothing is
 * installed in the parent context. */
long cfjit_run_i64_isolated(cfjit_ctx, const void *data, long n, const char *name, long arg,
                            long *out, char *err, long errn);

/* Borrow argc (0..8) consecutive longs. args may be NULL only for zero arguments.
 * The module entry must match every argument and the requested return (long or void).
 * As above, call uses a loaded entry and run loads the supplied module in the child. */
long cfjit_call_i64v_isolated(cfjit_ctx, const char *name, const long *args, long argc,
                              long *out, char *err, long errn);
long cfjit_run_i64v_isolated(cfjit_ctx, const void *data, long n, const char *name,
                             const long *args, long argc, long *out, char *err, long errn);
long cfjit_call_void_isolated(cfjit_ctx, const char *name, const long *args, long argc,
                              char *err, long errn);
long cfjit_run_void_isolated(cfjit_ctx, const void *data, long n, const char *name,
                             const long *args, long argc, char *err, long errn);

/* Unmap module n and drop its metadata. 0 on success, -1 invalid context
 * or module, -2 the context is executing an isolated callback or another
 * live or retired module still imports it. */
long cfjit_unload(cfjit_ctx, long n);

/* Replaces module `n` by the .cir in data[0..len): the new one is linked first, then the other modules'
 * calls into the old one are rebound to the functions of the same names in the new one. The old module
 * stays mapped (code running in it finishes); free it with cfjit_unload when nothing runs there. The
 * handle of the new module, or a negative code. In addition to load failures,
 * -1 covers a stale or retired module, -5 a missing dependency (bindings
 * unchanged), -6 a replacement from the context's own isolated callback.
 * Imported names must keep their ABI. */
long cfjit_replace(cfjit_ctx, long n, const void *data, long len, char *err, long errn);

#endif
