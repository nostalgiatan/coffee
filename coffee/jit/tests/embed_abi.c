/* Compile only: cc -std=c11 -Iinclude -fsyntax-only tests/embed_abi.c */
#include "cfjit.h"

_Static_assert(_Generic((cfjit_ctx)0, int64_t: 1, default: 0), "cfjit_ctx must be int64_t");
#ifdef __LP64__
_Static_assert(_Generic((int64_t)0, long: 1, default: 0), "legacy LP64 long ABI");
#endif

#define CHECK_ABI(fn, type) _Static_assert(_Generic(&(fn), type: 1, default: 0), #fn " signature")

CHECK_ABI(cfjit_new, cfjit_ctx (*)(void));
CHECK_ABI(cfjit_owner_new, cfjit_ctx (*)(void));
CHECK_ABI(cfjit_prepare, int64_t (*)(const void *, int64_t, char *, int64_t));
CHECK_ABI(cfjit_load_prepared, int64_t (*)(cfjit_ctx, int64_t, char *, int64_t));
CHECK_ABI(cfjit_prepared_release, int64_t (*)(int64_t));
CHECK_ABI(cfjit_owner_replace, int64_t (*)(cfjit_ctx, int64_t, const void *, int64_t, char *, int64_t));
CHECK_ABI(cfjit_owner_drain, int64_t (*)(cfjit_ctx));
CHECK_ABI(cfjit_owner_progress, int64_t (*)(cfjit_ctx, int64_t, int64_t *));
CHECK_ABI(cfjit_owner_budget, int64_t (*)(cfjit_ctx, int64_t, int64_t));
CHECK_ABI(cfjit_owner_metrics, int64_t (*)(cfjit_ctx, int64_t, int64_t *));
CHECK_ABI(cfjit_owner_cache_hits, int64_t (*)(cfjit_ctx, int64_t));
CHECK_ABI(cfjit_owner_executable_bytes, int64_t (*)(cfjit_ctx, int64_t));
CHECK_ABI(cfjit_with_scope, int64_t (*)(cfjit_ctx, int64_t, const char *, int64_t,
                                        cfjit_scope_fn, void *, char *, int64_t));
CHECK_ABI(cfjit_scope_revoke, int64_t (*)(cfjit_scope));
CHECK_ABI(cfjit_scope_i64v, int64_t (*)(cfjit_scope, const int64_t *, int64_t, int64_t *));
CHECK_ABI(cfjit_scope_f64v, int64_t (*)(cfjit_scope, const double *, int64_t, double *));
CHECK_ABI(cfjit_direct_i64_0, int64_t (*)(cfjit_scope, int64_t *));
CHECK_ABI(cfjit_direct_i64_1, int64_t (*)(cfjit_scope, int64_t, int64_t *));
CHECK_ABI(cfjit_direct_i64_2, int64_t (*)(cfjit_scope, int64_t, int64_t, int64_t *));
CHECK_ABI(cfjit_direct_f64_0, int64_t (*)(cfjit_scope, double *));
CHECK_ABI(cfjit_direct_f64_1, int64_t (*)(cfjit_scope, double, double *));
CHECK_ABI(cfjit_direct_f64_2, int64_t (*)(cfjit_scope, double, double, double *));
CHECK_ABI(cfjit_scope_batch_i64, int64_t (*)(cfjit_scope, const int64_t *, int64_t, int64_t, int64_t *));
CHECK_ABI(cfjit_scope_batch_f64, int64_t (*)(cfjit_scope, const double *, int64_t, int64_t, double *));
CHECK_ABI(cfjit_free, void (*)(cfjit_ctx));
CHECK_ABI(cfjit_close, int64_t (*)(cfjit_ctx));
CHECK_ABI(cfjit_register, int64_t (*)(cfjit_ctx, const char *, void *));
CHECK_ABI(cfjit_register_parallel, int64_t (*)(cfjit_ctx, const char *, void *));
CHECK_ABI(cfjit_load_source, int64_t (*)(cfjit_ctx, const void *, int64_t, char *, int64_t));
CHECK_ABI(cfjit_load, int64_t (*)(cfjit_ctx, const void *, int64_t, char *, int64_t));
CHECK_ABI(cfjit_unsafe_sym, void *(*)(cfjit_ctx, const char *));
CHECK_ABI(cfjit_unload, int64_t (*)(cfjit_ctx, int64_t));
CHECK_ABI(cfjit_replace, int64_t (*)(cfjit_ctx, int64_t, const void *, int64_t, char *, int64_t));

typedef int64_t (*call_i64v)(cfjit_ctx, const char *, const int64_t *, int64_t,
                             int64_t *, char *, int64_t);
typedef int64_t (*call_void)(cfjit_ctx, const char *, const int64_t *, int64_t, char *, int64_t);
CHECK_ABI(cfjit_call_i64v, call_i64v);
CHECK_ABI(cfjit_call_i64v_isolated, call_i64v);
CHECK_ABI(cfjit_call_void, call_void);
CHECK_ABI(cfjit_call_void_isolated, call_void);
CHECK_ABI(cfjit_call_f64v, int64_t (*)(cfjit_ctx, const char *, const double *, int64_t,
                                       double *, char *, int64_t));
_Static_assert(sizeof(cfjit_bound_i64) == 5 * sizeof(int64_t), "integer binding size");
CHECK_ABI(cfjit_bind_i64, int64_t (*)(cfjit_ctx, const char *, int64_t,
                                      cfjit_bound_i64 *, char *, int64_t));
CHECK_ABI(cfjit_call_bound_i64v, int64_t (*)(cfjit_ctx, const cfjit_bound_i64 *,
                                              const int64_t *, int64_t, int64_t *, char *, int64_t));
CHECK_ABI(cfjit_map_bound_i64, int64_t (*)(cfjit_ctx, const cfjit_bound_i64 *,
                                           const int64_t *, int64_t, int64_t *, int64_t,
                                           char *, int64_t));

CHECK_ABI(cfjit_submit_i64v, call_void);
CHECK_ABI(cfjit_submit_void, call_void);
CHECK_ABI(cfjit_wait, int64_t (*)(cfjit_ctx, int64_t, int64_t *, int64_t, char *, int64_t));
CHECK_ABI(cfjit_cancel, int64_t (*)(cfjit_ctx, int64_t));

CHECK_ABI(cfjit_call_i64_isolated, int64_t (*)(cfjit_ctx, const char *, int64_t,
                                               int64_t *, char *, int64_t));
CHECK_ABI(cfjit_run_i64_isolated, int64_t (*)(cfjit_ctx, const void *, int64_t, const char *,
                                              int64_t, int64_t *, char *, int64_t));
CHECK_ABI(cfjit_run_i64v_isolated, int64_t (*)(cfjit_ctx, const void *, int64_t, const char *,
                                               const int64_t *, int64_t, int64_t *, char *, int64_t));
CHECK_ABI(cfjit_run_void_isolated, int64_t (*)(cfjit_ctx, const void *, int64_t, const char *,
                                               const int64_t *, int64_t, char *, int64_t));

CHECK_ABI(cfjit_run, int64_t (*)(const char *, const void *, int64_t, const char *,
                                 const int64_t *, int64_t, int64_t *, int64_t,
                                 int64_t, int64_t, char *, int64_t));
CHECK_ABI(cfjit_run_i64v_worker, int64_t (*)(const char *, const void *, int64_t, const char *,
                                             const int64_t *, int64_t, int64_t *, int64_t, char *, int64_t));
CHECK_ABI(cfjit_run_void_worker, int64_t (*)(const char *, const void *, int64_t, const char *,
                                             const int64_t *, int64_t, int64_t, char *, int64_t));
CHECK_ABI(cfjit_map_i64, int64_t (*)(cfjit_ctx, const char *, const int64_t *, int64_t,
                                      int64_t *, int64_t, char *, int64_t));
