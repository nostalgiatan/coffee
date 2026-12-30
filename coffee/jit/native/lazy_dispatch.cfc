c def cfjit_sched_start(h: int, mod_h: int, count: int) -> int:
c def cfjit_sched_pack(h: int, mod_h: int) -> void:
c def cfjit_sched_budget(h: int, mod_h: int, units: int) -> int:
c def cfjit_sched_stats(h: int, mod_h: int, out: object) -> int:
c def cfjit_sched_wait(h: int, mod_h: int, index: int) -> int:
c def cfjit_sched_heat(h: int, mod_h: int, index: int) -> int:
c def cfjit_sched_stop(h: int, mod_h: int) -> int:
c def cfjit_sched_cancel(h: int, mod_h: int) -> int:
c def cfjit_sched_pause(block: int) -> int:
c def cfjit_sched_resume() -> void:
c def cfjit_dispatch_f64(addr: int, args: object, argc: int, out: object) -> int:
c def cfjit_map_affine(src: object, dst: object, n: int, multiplier: int, bias: int) -> void:
c def cfjit_scope_run(token: int, signature: int, addr: int, callback: object, user: object, affine: int, multiplier: int, bias: int) -> void:
c def cfjit_scope_invalidate(token: int) -> int:
c def cfjit_scope_apply_checked(token: int, kind: int, args: object, argc: int, rows: int, out: object) -> int:
