c def cfjit_caps() -> int:
# Optional trusted source front end. Check bit 7 and link a supporting library.
c def cfjit_load_source(h: int, source: object, size: int, err: object, errn: int) -> int:
c def cfjit_new() -> int:
# Managed contexts require the threaded library. Standalone cfjit.o returns 0.
c def cfjit_owner_new() -> int:
c def cfjit_prepare(data: object, n: int, err: object, errn: int) -> int:
c def cfjit_load_prepared(h: int, key: int, err: object, errn: int) -> int:
c def cfjit_prepared_release(key: int) -> int:
c def cfjit_owner_replace(h: int, n: int, data: object, size: int, err: object, errn: int) -> int:
# Nonblocking. -6 while publishing or draining older checked invocations.
c def cfjit_owner_drain(h: int) -> int:
# Four int slots for total groups, ready groups, hot upgrades and failures.
c def cfjit_owner_progress(h: int, generation: int, out: object) -> int:
c def cfjit_owner_budget(h: int, generation: int, units: int) -> int:
# Eight int slots for managed generation metrics, in cfjit.h order.
c def cfjit_owner_metrics(h: int, generation: int, out: object) -> int:
c def cfjit_owner_cache_hits(h: int, generation: int) -> int:
c def cfjit_owner_executable_bytes(h: int, generation: int) -> int:
c def cfjit_close(h: int) -> int:
c def cfjit_free(h: int) -> void:
c def cfjit_register(h: int, name: str, fn_addr: object) -> int:
# Only for thread-safe, reentrant host functions. Only the coordinator calls the standalone API.
c def cfjit_register_parallel(h: int, name: str, fn_addr: object) -> int:
c def cfjit_load(h: int, data: object, n: int, err: object, errn: int) -> int:
c def cfjit_unsafe_sym(h: int, name: str) -> object:
c def cfjit_unload(h: int, n: int) -> int:
c def cfjit_replace(h: int, n: int, data: object, size: int, err: object, errn: int) -> int:
# Reclaim n on success. Stop direct calls first and reap all pending jobs.
c def cfjit_swap(h: int, n: int, data: object, size: int, err: object, errn: int) -> int:
c def cfjit_call_i64v(h: int, name: str, args: object, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_void(h: int, name: str, args: object, argc: int, err: object, errn: int) -> int:
# Trusted 0..4 f64 arguments and f64 result. Standalone cfjit.o returns -8.
c def cfjit_call_f64v(h: int, name: str, args: object, argc: int, out: object, err: object, errn: int) -> int:
# A binding occupies five integer words. No release. Rebind after replacement.
c def cfjit_bind_i64(h: int, name: str, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_bound_i64v(h: int, entry: object, args: object, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_i64_isolated(h: int, name: str, arg: int, out: object, err: object, errn: int) -> int:
c def cfjit_run_i64_isolated(h: int, data: object, n: int, name: str, arg: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_i64v_isolated(h: int, name: str, args: object, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_run_i64v_isolated(h: int, data: object, n: int, name: str, args: object, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_void_isolated(h: int, name: str, args: object, argc: int, err: object, errn: int) -> int:
c def cfjit_run_void_isolated(h: int, data: object, n: int, name: str, args: object, argc: int, err: object, errn: int) -> int:

# Submit forks a snapshot in a single-threaded Linux parent. Reap each positive job before close.
c def cfjit_submit_i64v(h: int, name: str, args: object, argc: int, err: object, errn: int) -> int:
c def cfjit_submit_void(h: int, name: str, args: object, argc: int, err: object, errn: int) -> int:
# Wait takes a result pointer for i64 or 0 as object for void. Timeout starts here (0 means unlimited).
c def cfjit_wait(h: int, job: int, out: object, timeout_ms: int, err: object, errn: int) -> int:
c def cfjit_cancel(h: int, job: int) -> int:
# Single-threaded Linux parent. Discard this context's results and reap its jobs.
c def cfjit_cancel_all(h: int) -> int:
# Trusted unary integer map, available in the packaged cfjit.o. No callbacks.
c def cfjit_map_i64(h: int, name: str, inputs: object, n: int, outputs: object, workers: int, err: object, errn: int) -> int:
c def cfjit_map_bound_i64(h: int, entry: object, inputs: object, n: int, outputs: object, workers: int, err: object, errn: int) -> int:
# Synchronous callback token, valid only within this thread and scope.
c def cfjit_with_scope(h: int, generation: int, name: str, signature: int, callback: object, user: object, err: object, errn: int) -> int:
c def cfjit_scope_revoke(token: int) -> int:
c def cfjit_scope_i64v(token: int, args: object, argc: int, out: object) -> int:
c def cfjit_scope_f64v(token: int, args: object, argc: int, out: object) -> int:
c def cfjit_direct_i64_0(token: int, out: object) -> int:
c def cfjit_direct_i64_1(token: int, a: int, out: object) -> int:
c def cfjit_direct_i64_2(token: int, a: int, b: int, out: object) -> int:
c def cfjit_direct_f64_0(token: int, out: object) -> int:
c def cfjit_direct_f64_1(token: int, a: float, out: object) -> int:
c def cfjit_direct_f64_2(token: int, a: float, b: float, out: object) -> int:
c def cfjit_scope_batch_i64(token: int, args: object, argc: int, rows: int, out: object) -> int:
c def cfjit_scope_batch_f64(token: int, args: object, argc: int, rows: int, out: object) -> int:
# Cross-platform worker process API (Linux POSIX libraries and Windows x86-64 DLL).
c def cfjit_run(exe: str, data: object, n: int, name: str, args: object, argc: int, out: object, mode: int, timeout_ms: int, heap_mb: int, err: object, errn: int) -> int:
c def cfjit_run_i64v_worker(exe: str, data: object, n: int, name: str, args: object, argc: int, out: object, timeout_ms: int, err: object, errn: int) -> int:
c def cfjit_run_void_worker(exe: str, data: object, n: int, name: str, args: object, argc: int, timeout_ms: int, err: object, errn: int) -> int:
c def cfjit_load_constant_i64(h: int, data: object, n: int, name: object, argc: int, value: int, err: object, errn: int) -> int:
