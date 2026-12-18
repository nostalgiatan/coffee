c def cfjit_registry_lock() -> void:
c def cfjit_registry_unlock() -> void:
c def cfjit_codegen_lock() -> void:
c def cfjit_codegen_unlock() -> void:
c def cfjit_range_start(record: int, task: int) -> int:
c def cfjit_range_join(record: int) -> void:
c def cfjit_win_pending(h: int) -> int:
c def cfjit_win_snapshot_record(ctx: int, mod_h: int, data: object, len_: int, base: int, data_at: int, rw_size: int) -> void:
c def cfjit_win_snapshot_drop(ctx: int, mod_h: int) -> void:
c def cfjit_win_snapshot_register(ctx: int, name: object, fn_addr: object) -> void:
